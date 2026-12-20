/**
 * @file    tiny_snprintf.c
 * @brief   极简 snprintf 实现，替代 newlib 的完整格式化库以压缩 Flash。
 *
 * 支持本项目用到的格式：%s %c %u %d %i %x %X %lu %ld，
 * 以及 '-' 左对齐、'0' 补零和十进制宽度（如 %02X、%-16s、%3u）。
 * 不支持浮点、精度和动态宽度；超出缓冲区的字符仍计入返回值。
 */

#include <stdarg.h>
#include <stddef.h>

static void tiny_emit(char *buffer, size_t size, size_t *position, char value)
{
    if ((size > 0U) && (*position < (size - 1U)))
    {
        buffer[*position] = value;
    }
    (*position)++;
}

static void tiny_pad(char *buffer, size_t size, size_t *position,
                     char value, int count)
{
    while (count-- > 0)
    {
        tiny_emit(buffer, size, position, value);
    }
}

static void tiny_unsigned(char *buffer, size_t size, size_t *position,
                          unsigned long value, unsigned int base, int upper,
                          int width, int zero_pad, int left_align)
{
    char digits[32];
    int count = 0;
    int pad;

    do
    {
        unsigned int digit = (unsigned int)(value % base);

        value /= base;
        digits[count++] = (char)((digit < 10U) ? ('0' + digit) :
                                 (upper ? ('A' + digit - 10U) : ('a' + digit - 10U)));
    } while ((value != 0UL) && (count < (int)sizeof(digits)));

    pad = width - count;
    if ((left_align == 0) && (zero_pad == 0))
    {
        tiny_pad(buffer, size, position, ' ', pad);
    }
    if ((left_align == 0) && (zero_pad != 0))
    {
        tiny_pad(buffer, size, position, '0', pad);
    }
    while (count > 0)
    {
        tiny_emit(buffer, size, position, digits[--count]);
    }
    if (left_align != 0)
    {
        tiny_pad(buffer, size, position, ' ', pad);
    }
}

int Tiny_Snprintf(char *buffer, size_t size, const char *format, ...)
{
    va_list args;
    size_t position = 0U;
    const char *cursor = format;

    if ((buffer == NULL) || (size == 0U) || (format == NULL))
    {
        return 0;
    }

    va_start(args, format);
    while (*cursor != '\0')
    {
        int left_align = 0;
        int zero_pad = 0;
        int width = 0;
        int is_long = 0;
        char spec;

        if (*cursor != '%')
        {
            tiny_emit(buffer, size, &position, *cursor++);
            continue;
        }
        cursor++;

        while ((*cursor == '-') || (*cursor == '0'))
        {
            if (*cursor == '-')
            {
                left_align = 1;
            }
            else
            {
                zero_pad = 1;
            }
            cursor++;
        }
        while ((*cursor >= '0') && (*cursor <= '9'))
        {
            width = (width * 10) + (*cursor - '0');
            cursor++;
        }
        if (*cursor == 'l')
        {
            is_long = 1;
            cursor++;
        }

        spec = *cursor;
        if (spec != '\0')
        {
            cursor++;
        }

        switch (spec)
        {
            case 's':
            {
                const char *text = va_arg(args, const char *);
                int length = 0;
                int pad;

                if (text == NULL)
                {
                    text = "(null)";
                }
                while (text[length] != '\0')
                {
                    length++;
                }
                pad = width - length;
                if (left_align == 0)
                {
                    tiny_pad(buffer, size, &position, ' ', pad);
                }
                for (int i = 0; i < length; i++)
                {
                    tiny_emit(buffer, size, &position, text[i]);
                }
                if (left_align != 0)
                {
                    tiny_pad(buffer, size, &position, ' ', pad);
                }
                break;
            }
            case 'c':
                tiny_emit(buffer, size, &position, (char)va_arg(args, int));
                break;
            case 'd':
            case 'i':
            {
                long value = is_long ? va_arg(args, long) : (long)va_arg(args, int);
                unsigned long magnitude;

                if (value < 0L)
                {
                    tiny_emit(buffer, size, &position, '-');
                    magnitude = (unsigned long)(-(value + 1L)) + 1UL;
                }
                else
                {
                    magnitude = (unsigned long)value;
                }
                tiny_unsigned(buffer, size, &position, magnitude, 10U, 0,
                              (width > 0) ? (width - ((value < 0L) ? 1 : 0)) : 0,
                              zero_pad, left_align);
                break;
            }
            case 'u':
                tiny_unsigned(buffer, size, &position,
                              is_long ? va_arg(args, unsigned long) :
                                        (unsigned long)va_arg(args, unsigned int),
                              10U, 0, width, zero_pad, left_align);
                break;
            case 'x':
            case 'X':
                tiny_unsigned(buffer, size, &position,
                              is_long ? va_arg(args, unsigned long) :
                                        (unsigned long)va_arg(args, unsigned int),
                              16U, (spec == 'X'), width, zero_pad, left_align);
                break;
            case '%':
                tiny_emit(buffer, size, &position, '%');
                break;
            default:
                if (spec != '\0')
                {
                    tiny_emit(buffer, size, &position, spec);
                }
                break;
        }
    }
    va_end(args);

    if (position < size)
    {
        buffer[position] = '\0';
    }
    else
    {
        buffer[size - 1U] = '\0';
    }

    return (int)position;
}
