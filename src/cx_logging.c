#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cx_logging.h"

#define CX_LOG_CAT_DELIM ':'
#define CX_LOG_CAT_STR_BUF_LEN 2048
#define CX_MAX_LOG_CATS 128

struct cx_log_cat {
	char*  s_display_str;
	size_t display_str_len;
	int    min_level;
};

static int  cx_log_find_cat(const char* s_cat, size_t cat_len, struct cx_log_cat** pp_out_cat);
static int  cx_log_is_level_and_cat_visible(const char* s_cat, int level);
static void cx_log_print_prefix(FILE* p_file, int log_level, const char* s_category);
static void cx_log_fputs_enabled(const char* s, FILE* p_file);
static void cx_log_fputs_disabled(const char* s, FILE* p_file);

static const char* k_log_level_strings[] = {
	CX_LOG_LABEL_TRACE,
	CX_LOG_LABEL_INFO,
	CX_LOG_LABEL_WARNING,
	CX_LOG_LABEL_ERROR,
	CX_LOG_LABEL_UNDEFINED
};

static const char* k_log_level_colors[] = {
	CX_LOG_COLOR_TRACE,
	CX_LOG_COLOR_INFO,
	CX_LOG_COLOR_WARNING,
	CX_LOG_COLOR_ERROR,
	CX_LOG_COLOR_UNDEFINED
};

static char              log_cat_str_buf[CX_LOG_CAT_STR_BUF_LEN];
static char*             p_log_cat_str_buf_next = log_cat_str_buf;
static struct cx_log_cat log_cats[CX_MAX_LOG_CATS];
static int               log_cat_global_min_level = CX_LOG_LEVEL_TRACE;
static size_t            log_cat_count;
static void(*f_log_fputs)(const char*, FILE*) = cx_log_fputs_enabled;

void cx_log(int level, const char* s_cat, const char* s_msg) {
	if (!cx_log_is_level_and_cat_visible(s_cat, level)) {
		return;
	}

	FILE* const p_file = level == CX_LOG_LEVEL_ERROR ? stderr : stdout;

	cx_log_print_prefix(p_file, level, s_cat);

	(void)fputs(s_msg, p_file);

    f_log_fputs("\x1b[0m", p_file);
}

void cx_log_fmt(int level, const char* s_cat, const char* s_fmt, ...) {
	if (!cx_log_is_level_and_cat_visible(s_cat, level)) {
		return;
	}

	FILE* const p_file = level == CX_LOG_LEVEL_ERROR ? stderr : stdout;
	
	cx_log_print_prefix(p_file, level, s_cat);

	va_list args;
	va_start(args, s_fmt);
	
	// Suppress warning about passing non-literal string to printf func.	
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat-nonliteral"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#endif
	(void)vfprintf(p_file, s_fmt, args);
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNU__)
#pragma GCC diagnostic pop
#endif

	va_end(args);

    f_log_fputs("\x1b[0m", p_file);
}

void cx_log_cat_set(const char *s_cat, int min_level) {

	const char* s_log_level_label;
	switch (min_level) {
		case CX_LOG_LEVEL_SILENT:  s_log_level_label = "silent"; break;
		case CX_LOG_LEVEL_TRACE:   s_log_level_label = "trace"; break;
		case CX_LOG_LEVEL_INFO:    s_log_level_label = "info"; break;
		case CX_LOG_LEVEL_WARNING: s_log_level_label = "warning"; break;
		case CX_LOG_LEVEL_ERROR:   s_log_level_label = "error"; break;
		default:                   s_log_level_label = "undefined"; break;
	};

	if (!s_cat) {
		log_cat_global_min_level = min_level;
		CX_LOG_FMT(INFO, LOGGING, "Global log level set to: %s\n", s_log_level_label);
		return;
	}

	struct cx_log_cat* p_cat;

	if (!cx_log_find_cat(s_cat, 0, &p_cat)) {
		if (log_cat_count == CX_MAX_LOG_CATS) {
			CX_LOG_FMT(ERROR, LOGGING, "Couldn't create new log category '%s': limit exceeded.\n", s_cat);
			return;
		}

		const size_t cat_len = strlen(s_cat);
		const size_t log_cat_str_buf_available =
			(size_t)(p_log_cat_str_buf_next - log_cat_str_buf) - CX_LOG_CAT_STR_BUF_LEN;

		if (log_cat_str_buf_available < cat_len) {
			CX_LOG_FMT(ERROR, LOGGING, "Couldn't create new log category '%s': not enough memory.\n", s_cat);
			return;
		}

		*p_cat = (struct cx_log_cat) {
			.s_display_str = p_log_cat_str_buf_next,
			.display_str_len = cat_len,
		};
		
		strcpy(p_cat->s_display_str, s_cat);
		p_log_cat_str_buf_next += p_cat->display_str_len;
		++log_cat_count;
	}

	p_cat->min_level = min_level;
	CX_LOG_FMT(INFO, LOGGING, "Log category level set: '%s' -> %s\n", s_cat, s_log_level_label);
	return;
}

void cx_log_set_color_output(int b_enabled) {
    f_log_fputs = b_enabled ? cx_log_fputs_enabled : cx_log_fputs_disabled;
}

int cx_log_find_cat(const char* s_cat, size_t cat_len, struct cx_log_cat** p_out_cat) {
	*p_out_cat = log_cats;

	for (; (*p_out_cat)->s_display_str; (*p_out_cat)++) {
		if (cat_len == 0) {
			if (strcmp(s_cat, (*p_out_cat)->s_display_str) == 0) {
				return CX_TRUE;
			}
			continue;
		}

		if ((*p_out_cat)->display_str_len == cat_len &&
			strncmp(
				s_cat,
				(*p_out_cat)->s_display_str,
				cat_len > (*p_out_cat)->display_str_len ? cat_len : (*p_out_cat)->display_str_len) == 0) {
			return CX_TRUE;
		}
	}
	
	return CX_FALSE;
}

int cx_log_is_level_and_cat_visible(const char* s_cat, int level) {
	if (log_cat_global_min_level > level || log_cat_global_min_level < 0) {
		return CX_FALSE;
	}

	if (s_cat == CX_LOG_CAT_DONTCARE) {
		return CX_TRUE;
	}

	const char* p = s_cat;
	size_t len = 0;

	for(;; ++len, p++) {
		if (*p != CX_LOG_CAT_DELIM && *p != '\0') {
			continue;
		}
		struct cx_log_cat* p_cat;
		const int cat_min_level = cx_log_find_cat(s_cat, len, &p_cat) ? p_cat->min_level : CX_LOG_LEVEL_INFO;
		const int b_visible = cat_min_level <= level && cat_min_level > CX_LOG_LEVEL_SILENT;  
		if (!b_visible || *p == '\0') {
			return b_visible;
		}
	}
}

void cx_log_print_prefix(FILE* p_file, int log_level, const char* s_category) {
	static char timestamp_str_buffer[20];

	time_t timestamp = time(0);
	struct tm* tm = localtime(&timestamp);
	(void)strftime(timestamp_str_buffer, sizeof(timestamp_str_buffer), "%Y-%m-%d %H:%M:%S", tm);

    f_log_fputs(k_log_level_colors[log_level], p_file);

	if (s_category) {
		(void)fprintf(p_file, "[%s]%s: (%s) ", timestamp_str_buffer, k_log_level_strings[log_level], s_category);
	} else {
		(void)fprintf(p_file, "[%s]%s: ", timestamp_str_buffer, k_log_level_strings[log_level]);
	}
}

void cx_log_fputs_enabled(const char* s, FILE* p_file) {
    CX_UNUSED(fputs(s, p_file));
};

void cx_log_fputs_disabled(const char* s, FILE* p_file) {
    CX_UNUSED(s);
    CX_UNUSED(p_file);
}
