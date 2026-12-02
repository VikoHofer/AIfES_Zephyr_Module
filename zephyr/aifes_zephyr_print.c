/*
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * printk backend for AIfES debug output (replaces the Arduino Serial glue
 * of AIfES for Arduino). Built with CONFIG_AIFES_PRINTING=y.
 */
#include <zephyr/sys/printk.h>
#include "aifes_config.h"

static int print_str(const char *s)
{
	printk("%s", s);
	return 0;
}

static int print_int(const char *format, int var)
{
	printk(format, var);
	return 0;
}

static int print_uint(const char *format, unsigned int var)
{
	printk(format, var);
	return 0;
}

static int print_long_int(const char *format, long int var)
{
	printk(format, var);
	return 0;
}

static int print_float(const char *format, float var)
{
#if defined(CONFIG_CBPRINTF_FP_SUPPORT)
	printk(format, (double)var);
#else
	/* No float support in printk: fixed three decimals. */
	ARG_UNUSED(format);
	long milli = (long)(var * 1000.0f + (var < 0 ? -0.5f : 0.5f));
	unsigned long abs_milli = milli < 0 ? -milli : milli;

	printk("%s%lu.%03lu", milli < 0 ? "-" : "", abs_milli / 1000, abs_milli % 1000);
#endif
	return 0;
}

int (*aiprint)(const char *string) = print_str;
int (*aiprint_int)(const char *format, int var) = print_int;
int (*aiprint_uint)(const char *format, unsigned int var) = print_uint;
int (*aiprint_long_int)(const char *format, long int var) = print_long_int;
int (*aiprint_float)(const char *format, float var) = print_float;
