#include "uniter/drivers.h"
#include "uniter/io.h"

#define CMOS_ADDR 0x70
#define CMOS_DATA 0x71

static uint8_t cmos_read(uint8_t reg) {
    outb(CMOS_ADDR, reg);
    return inb(CMOS_DATA);
}

static int rtc_updating(void) {
    return (cmos_read(0x0A) & 0x80) != 0;
}

static uint8_t bcd_to_bin(uint8_t v) {
    return (uint8_t)((v & 0x0F) + ((v >> 4) * 10));
}

uint8_t rtc_convert_hour_12_to_24(uint8_t hour_val, int is_pm) {
    uint8_t h12 = (uint8_t)(hour_val & 0x7F);
    if (is_pm) {
        return (h12 == 12) ? 12 : (uint8_t)(h12 + 12);
    }
    return (h12 == 12) ? 0 : h12;
}

void rtc_read(rtc_time_t *out) {
    if (!out) return;

    uint8_t sec, min, hour, day, month, year, reg_b;
    uint8_t last_sec, last_min, last_hour, last_day, last_month, last_year;

    /* Double-read until two consecutive snapshots match (avoids rollover tearing) */
    do {
        while (rtc_updating()) {}
        sec   = cmos_read(0x00);
        min   = cmos_read(0x02);
        hour  = cmos_read(0x04);
        day   = cmos_read(0x07);
        month = cmos_read(0x08);
        year  = cmos_read(0x09);

        while (rtc_updating()) {}
        last_sec   = cmos_read(0x00);
        last_min   = cmos_read(0x02);
        last_hour  = cmos_read(0x04);
        last_day   = cmos_read(0x07);
        last_month = cmos_read(0x08);
        last_year  = cmos_read(0x09);
    } while (sec != last_sec || min != last_min || hour != last_hour ||
             day != last_day || month != last_month || year != last_year);

    reg_b = cmos_read(0x0B);
    int is_pm = (hour & 0x80) != 0;

    if (!(reg_b & 0x04)) {
        sec   = bcd_to_bin(sec);
        min   = bcd_to_bin(min);
        hour  = bcd_to_bin((uint8_t)(hour & 0x7F));
        day   = bcd_to_bin(day);
        month = bcd_to_bin(month);
        year  = bcd_to_bin(year);
    } else {
        hour = (uint8_t)(hour & 0x7F);
    }

    if (!(reg_b & 0x02)) {
        hour = rtc_convert_hour_12_to_24(hour, is_pm);
    }

    out->second = sec;
    out->minute = min;
    out->hour   = hour;
    out->day    = day;
    out->month  = month;
    out->year   = (uint16_t)(2000 + year);
}
