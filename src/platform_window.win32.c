#include "cx_logging.h"
#include "platform_window.win32.h"
#include "platform_window.h"

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
enum key         vk_to_key(WORD vk);

cx_result platform_window_create(
    uint32_t width, uint32_t height,
    const char* s_title,
    void(*p_callback_on_created)(struct platform_window*, void*),
    void* p_callback_on_created_user_ptr,
    struct platform_window* p_out_window) {
	
    *p_out_window = (struct platform_window){0};
	
	struct platform_window_win32_internals* p_internals = (void*)p_out_window->internals_.bytes_;

	HINSTANCE hinstance = GetModuleHandle(NULL);

	const WNDCLASS wndclass = {
		.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC,
		.lpfnWndProc = wnd_proc,
		.cbWndExtra = sizeof(struct platform_window*),
		.hInstance = hinstance,
		.hCursor = LoadCursor(0, IDC_ARROW),
		.lpszClassName = "cx",
	};

	const DWORD style =
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_VISIBLE;
	const DWORD styleex = WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE;

	static int b_wndclass_registered = 0;

	if (!b_wndclass_registered) {
		if (!RegisterClass(&wndclass)) {
			return CX_ERROR_OS;
		}
		b_wndclass_registered = 1;
	}
	
	RECT rect = {
		.right = width ? (LONG)width : 800,
		.bottom = height ? (LONG)height : 600,
	};
	AdjustWindowRectEx(&rect, style, FALSE, styleex);

	*p_out_window = (struct platform_window) {
		.f_callback_on_created_ = p_callback_on_created,
		.p_callback_on_created_user_ptr_ = p_callback_on_created_user_ptr
	};

	HWND hwnd = CreateWindowEx(
		styleex,
		wndclass.lpszClassName,
		s_title,
		style,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		rect.right - rect.left,
		rect.bottom - rect.top,
		0,
		0,
		hinstance,
		(LPVOID)p_out_window
	);

	if (!hwnd) {
		return CX_ERROR_OS;
	}

	p_internals->hwnd = hwnd;

#ifdef CX_WIN32_DWM
    // Dark title bar
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));

    // Native Mica backdrop
    enum DWM_SYSTEMBACKDROP_TYPE backdrop = DWMSBT_AUTO;
    DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &backdrop, sizeof(backdrop));
#endif

	return CX_SUCCESS;
}

void platform_window_destroy(struct platform_window* p_window) {
	if (p_window->f_callback_on_close_) {
		p_window->f_callback_on_close_(p_window, p_window->p_callback_on_close_user_ptr_);
	}

	struct platform_window_win32_internals* p_internals = (void*)p_window->internals_.bytes_;
	ReleaseDC(p_internals->hwnd, p_internals->hdc);
	DestroyWindow(p_internals->hwnd);

	*p_window = (struct platform_window){0};
}

void platform_window_poll_events(struct platform_window* p_window) {
	struct platform_window_win32_internals* p_internals = (void*)p_window->internals_.bytes_;

	MSG msg;
	while (PeekMessage(&msg, p_internals->hwnd, 0, 0, PM_REMOVE)) {
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}

	p_window->mouse_pos_old_[0] = p_window->mouse_pos_[0];
	p_window->mouse_pos_old_[1] = p_window->mouse_pos_[1];
}

int platform_window_is_open(const struct platform_window* p_window) {
	const struct platform_window_win32_internals* p_internals = (const void*)p_window->internals_.bytes_;
	return IsWindow(p_internals->hwnd) == TRUE;
}

void platform_window_size(const struct platform_window* p_window, unsigned int* p_width, unsigned int* p_height) {
	const struct platform_window_win32_internals* p_internals = (const void*)p_window->internals_.bytes_;

	RECT client_rect;
	GetClientRect(p_internals->hwnd, &client_rect);
	*p_width = (uint32_t)client_rect.right;
	*p_height = (uint32_t)client_rect.bottom;
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
	LRESULT result = 0;

	struct platform_window* p_window = (void*)(GetWindowLongPtr(hwnd, 0));
	struct platform_window_win32_internals* p_internals = (void*)p_window->internals_.bytes_;

	switch (msg) {
		case WM_CREATE: {
			const CREATESTRUCT* p_createstruct = (const CREATESTRUCT*)lparam;
			p_window = p_createstruct->lpCreateParams;
			p_internals = (void*)p_window->internals_.bytes_;

			HDC hdc = GetDC(hwnd);
			
			RECT rect = {0};
			SetRectEmpty(&rect);
			AdjustWindowRectEx(&rect, (DWORD)p_createstruct->style, FALSE, p_createstruct->dwExStyle);

			p_internals->hwnd = hwnd;
			p_internals->hdc = hdc;

			SetWindowLongPtr(hwnd, 0, (LONG_PTR)p_window);

			if (p_window->f_callback_on_created_) {
				p_window->f_callback_on_created_(p_window, p_window->p_callback_on_created_user_ptr_);
			}

			break;
		}

		case WM_CLOSE: {
			platform_window_destroy(p_window);
			break;
		}

		case WM_SETFOCUS: {
			if (p_window->f_callback_on_focus_change_) {
				p_window->f_callback_on_focus_change_(
                    p_window, p_window->p_callback_on_focus_change_user_ptr_, CX_TRUE);
			}
			break;
		}

		case WM_KILLFOCUS: {
			if (p_window->f_callback_on_focus_change_) {
				p_window->f_callback_on_focus_change_(
                    p_window, p_window->p_callback_on_focus_change_user_ptr_, CX_FALSE);
			}
			break;
		}

		case WM_SIZE: {
			if (p_window->f_callback_on_resize_) {
				p_window->f_callback_on_resize_(
                    p_window, p_window->p_callback_on_resize_user_ptr_, LOWORD(lparam), HIWORD(lparam));
			}
			break;
		}

		case WM_KEYDOWN:
		case WM_KEYUP:
		case WM_SYSKEYDOWN:
		case WM_SYSKEYUP: {
			if (!p_window->f_callback_on_key_) {
				break;
			}
				
			WORD vk = LOWORD(wparam);

			WORD repeat_count = LOWORD(lparam);

			WORD flags = HIWORD(lparam);
			
			WORD scancode = LOBYTE(flags);
			if ((flags & KF_EXTENDED) == KF_EXTENDED) {
				scancode = MAKEWORD(scancode, 0xE0);
			}

			BOOL b_is_up = (flags & KF_UP) == KF_UP;

			if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) {
				vk = LOWORD(MapVirtualKeyW(scancode, MAPVK_VSC_TO_VK_EX));
			}

			const enum key key = vk_to_key(vk);

			for (WORD i = 0; i < repeat_count; ++i) {
				p_window->f_callback_on_key_(p_window, p_window->p_callback_on_key_user_ptr_, key, !b_is_up, CX_FALSE);
			}

			break;
		}

		case WM_LBUTTONDOWN: {
			if (p_window->f_callback_on_mouse_button_) {
				p_window->f_callback_on_mouse_button_(
                    p_window, p_window->p_callback_on_mouse_button_user_ptr_, MOUSE_BUTTON_left, CX_TRUE, 0);
			}
			break;
		}

		case WM_LBUTTONUP: {
			if (p_window->f_callback_on_mouse_button_) {
				p_window->f_callback_on_mouse_button_(
                    p_window, p_window->p_callback_on_mouse_button_user_ptr_, MOUSE_BUTTON_left, CX_FALSE, 0);
			}
			break;
		}

		case WM_RBUTTONDOWN: {
			if (p_window->f_callback_on_mouse_button_) {
				p_window->f_callback_on_mouse_button_(
                    p_window, p_window->p_callback_on_mouse_button_user_ptr_, MOUSE_BUTTON_right, CX_TRUE, 0);
			}
			break;
		}

		case WM_RBUTTONUP: {
			if (p_window->f_callback_on_mouse_button_) {
				p_window->f_callback_on_mouse_button_(
                    p_window, p_window->p_callback_on_mouse_button_user_ptr_, MOUSE_BUTTON_right, CX_FALSE, 0);
			}
			break;
		}

		case WM_MBUTTONDOWN: {
			if (p_window->f_callback_on_mouse_button_) {
				p_window->f_callback_on_mouse_button_(
                    p_window, p_window->p_callback_on_mouse_button_user_ptr_, MOUSE_BUTTON_middle, CX_TRUE, 0);
			}
			break;
		}

		case WM_MBUTTONUP: {
			if (p_window->f_callback_on_mouse_button_) {
				p_window->f_callback_on_mouse_button_(
                    p_window, p_window->p_callback_on_mouse_button_user_ptr_, MOUSE_BUTTON_middle, CX_FALSE, 0);
			}
			break;
		}

		case WM_MOUSEMOVE: {
			p_window->mouse_pos_[0] = (SHORT)LOWORD(lparam);
			p_window->mouse_pos_[1] = (SHORT)HIWORD(lparam);
			if (p_window->f_callback_on_mouse_move_) {
				const int delta_x = p_window->mouse_pos_[0] - p_window->mouse_pos_old_[0];
				const int delta_y = p_window->mouse_pos_[1] - p_window->mouse_pos_old_[1];
				p_window->f_callback_on_mouse_move_(
                    p_window, p_window->p_callback_on_mouse_move_user_ptr_, delta_x, delta_y, 0);
			}
			break;
		}

        case WM_CHAR: {
            if (p_window->f_callback_on_char_) {
                uint32_t charcode = (uint32_t)wparam;
                p_window->f_callback_on_char_(p_window, p_window->p_callback_on_char_user_ptr_, charcode);
            }
            break;
        }

		case WM_SETCURSOR: {
			DefWindowProc(hwnd, msg, wparam, lparam);
			break;
		}

		default: {
			result = DefWindowProc(hwnd, msg, wparam, lparam);
			break;
		}
	}

	return result;
}

enum key vk_to_key(WORD vk) {
	if (vk >= '0' && vk <= '9') {
		return KEY_0 + (vk - '0');
	}

	if (vk >= 'A' && vk <= 'Z') {
		return KEY_a + (vk - 'A');
	}

	switch (vk) {
		case VK_SPACE:    return KEY_space;
		case VK_LCONTROL: return KEY_ctrl_left;
		case VK_RCONTROL: return KEY_ctrl_right;
		case VK_LSHIFT:   return KEY_shift_left;
		case VK_RSHIFT:   return KEY_shift_right;
		case VK_RETURN:   return KEY_enter;
		case VK_BACK:     return KEY_backspace;
		case VK_LEFT:     return KEY_left;
		case VK_RIGHT:    return KEY_right;
		case VK_UP:       return KEY_up;
		case VK_DOWN:     return KEY_down;
		case VK_DELETE:   return KEY_delete;
        case VK_OEM_8:    return KEY_grave;
        default: {
            CX_LOG_FMT(WARNING, PLATFORM_WINDOW, "Unknown key: %d\n", vk);
            return KEY_unknown;
        }
	}
}
