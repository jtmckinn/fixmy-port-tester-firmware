/* HDMI pin view for the Mozzwald HDMI-T824-01 diagnostic breakout.
 * Pin routing validated 2026-12-15 on a live iBridge A3 against the
 * technician measurement table (Google Sheet, "HDMI pin / ibridge pin /
 * type-c" columns). Every numbered row in that table cross-checks against
 * the Type-C page lane layout in ycs_connectors.c.
 * Scan slots per HDMI pin (slot numbers are Type-C scan array indices):
 *   1 tx2+ ->5   2 tx2- ->6   3 shared ->18  4 cc2 ->17  5 d+ ->12
 *   6 d- ->13   7 sbu2 ->14   8 isolated (inferred GND?)  9 rx1- ->11 10 rx1+ ->10
 *   11 rx2+ ->0 (A11, measured)  12 rx2- ->1
 *   13 shared ->18  14 sbu1 ->2  15 d- ->3  16 d+ ->4
 *   17 cc1 ->16  18 shared ->18  19 tx1- ->8
 * The previous table had both screen column blocks mirrored and routed
 * slot 19, which does not exist in the 19-element scan array. */
#include "ycs_hdmi.h"
#include "ycs_battery.h"
#include "ycs_lcd.h"
#include "ycs_signal_select.h"
#include "ycs_result_thresholds.h"
#include "ycs_hdmi_diagram.inc"

#define YCS_HDMI_SLOT_NONE 0xFFU

/* Modified breakout: HDMI 8 shield was isolated from the VBUS test net.
 * Pins 3/13/18 still share slot 18; HDMI 8 is not measured. */
static uint8_t is_ground_group_pin(uint8_t pin)
{
    return pin == 3U || pin == 13U || pin == 18U;
}

static uint8_t is_expected_shared_voltage(float millivolts)
{
    /* Technician-observed post-isolation baseline: 0.947 V +/- 0.100 V. */
    return millivolts >= 847.0f && millivolts <= 1047.0f;
}

static const uint8_t scan_slot[19] = {
    5U, 6U, 18U, 17U, 12U, 13U, 14U, 18U, 11U, 10U,
    0U, 1U, 18U, 2U, 3U, 4U, 16U, 18U, 8U,
};
static const char *const signal_name[19] = {
    "D2+", "D2S", "D2-", "D1+", "D1S", "D1-", "D0+", "D0S", "D0-",
    "CK+", "CKS", "CK-", "CEC", "UTIL", "SCL", "SDA", "GND", "+5V", "HPD",
};
static ycs_type_c_scan_t latest_scan;
static uint8_t scan_valid;

/* Share the stock Type-C signal cutoffs. HDMI uses yellow for the original
 * green OL branch because its per-pin expected ranges are not established. */
static uint8_t is_ground(float millivolts)
{
    float volts = millivolts / 1000.0f;
    return (double)volts < YCS_RESULT_GROUND_V;
}

static uint8_t is_ground_sense(float millivolts)
{
    return millivolts / 1000.0f < YCS_RESULT_GROUND_SENSE_V;
}

static __attribute__((noinline)) uint16_t reading_color(uint8_t pin,
                                                         float millivolts)
{
    if (!scan_valid) {
        return 0x1107U;
    }
    float volts = millivolts / 1000.0f;
    if (volts >= YCS_RESULT_OVERLOAD_V) {
        return 0xF800U;
    }
    if (pin == 8U) {
        /* Inferred shield ground, not an ADC result. */
        return 0x2EE8U;
    }
    if (is_ground_group_pin(pin)) {
        return (is_ground_sense(millivolts) ||
                is_expected_shared_voltage(millivolts)) ? 0x2EE8U : 0xFFE0U;
    }
    if (is_ground(millivolts)) {
        return 0xF800U;
    }
    return volts > YCS_RESULT_OPEN_V ? 0xFFE0U : 0x2EE8U;
}

/* Keep the contact map callable for independent binary-level verification. */
__attribute__((noinline)) uint8_t ycs_hdmi_scan_slot(uint8_t hdmi_pin)
{
    return hdmi_pin >= 1U && hdmi_pin <= 19U ? scan_slot[hdmi_pin - 1U] : 0xFFU;
}

void ycs_hdmi_set_scan(const ycs_type_c_scan_t *scan)
{
    if (scan == 0) {
        return;
    }
    for (uint8_t i = 0U; i < 19U; ++i) {
        latest_scan.millivolts[i] = scan->millivolts[i];
    }
    scan_valid = 1U;
}

void ycs_hdmi_clear_scan(void)
{
    scan_valid = 0U;
}

static void reading_text(float millivolts, char out[5])
{
    if (!scan_valid) {
        out[0] = '-'; out[1] = '-'; out[2] = '.';
        out[3] = '-'; out[4] = '-';
        return;
    }
    if (millivolts / 1000.0f > YCS_RESULT_OPEN_V) {
        out[0] = ' '; out[1] = 'O'; out[2] = 'L';
        out[3] = ' '; out[4] = ' ';
        return;
    }
    if (!(millivolts >= 0.0f)) {
        millivolts = 0.0f;
    }
    uint16_t mv = (uint16_t)(millivolts + 0.5f);
    out[0] = (char)('0' + mv / 1000U);
    out[1] = '.';
    out[2] = (char)('0' + (mv / 100U) % 10U);
    out[3] = (char)('0' + (mv / 10U) % 10U);
    out[4] = (char)('0' + mv % 10U);
}

void ycs_hdmi_draw(void)
{
    ycs_signal_path_set_monitor(0U);
    ycs_lcd_clear(0U);
    ycs_lcd_fill_rect(42U, 40U, 42U, 213U, 0x1107U);
    ycs_lcd_fill_rect(156U, 40U, 42U, 213U, 0x1107U);
    ycs_lcd_blit_rgb565(84U, 30U, 72U, 233U, hdmi_diagram);
    ycs_lcd_draw_text(50U, 5U, "HDMI 19Pin", 16U, 0x2DABU, 0U);
    for (uint8_t row = 0U; row < 10U; ++row) {
        for (uint8_t side = 0U; side < 2U; ++side) {
            uint8_t pin = (uint8_t)(row * 2U + side + 1U);
            if (pin > 19U) {
                continue;
            }
            uint16_t y = (uint16_t)(49U + row * 20U);
            char reading[5];
            char display[7];
            char pin_number[3];
            const char *name = signal_name[pin - 1U];
            const uint8_t slot = ycs_hdmi_scan_slot(pin);
            /* Unobserved lanes (slot 0xFF) render as OL; 3.3 V sits between
             * the overload and open thresholds so color/text stay coherent. */
            float millivolts = slot == YCS_HDMI_SLOT_NONE
                                   ? 3300.0f
                                   : latest_scan.millivolts[slot];
            uint16_t color = reading_color(pin, millivolts);
            uint16_t foreground = scan_valid ? 0U : 0xFFFFU;
            uint8_t n = 0U;
            reading_text(millivolts, reading);
            uint8_t open = reading[1] == 'O' && reading[2] == 'L';
            if (scan_valid && pin == 8U) {
                display[0] = 'G';
                display[1] = 'N';
                display[2] = 'D';
                display[3] = '?';
                n = 4U;
            } else if (scan_valid && (is_ground_group_pin(pin) ?
                       is_ground_sense(millivolts) : is_ground(millivolts))) {
                display[0] = ' ';
                display[1] = 'G';
                display[2] = 'N';
                display[3] = 'D';
                display[4] = ' ';
                n = 5U;
            } else if (open) {
                display[n++] = 'O';
                display[n++] = 'L';
            } else {
                for (uint8_t j = 0U; j < 5U; ++j) {
                    display[n++] = reading[j];
                }
                if (scan_valid && is_ground_group_pin(pin) &&
                    is_expected_shared_voltage(millivolts)) {
                    display[n++] = '?';
                }
            }
            display[n] = '\0';
            pin_number[0] = (char)('0' + pin / 10U);
            pin_number[1] = (char)('0' + pin % 10U);
            pin_number[2] = '\0';
            if (side == 0U) {
                ycs_lcd_draw_text(8U, y - 2U, name, 16U, 0xFFFFU, 0U);
                if (scan_valid) {
                    ycs_lcd_fill_rect(42U, y, 42U, 16U, color);
                }
                ycs_lcd_draw_text(44U, y, display, 12U, foreground, color);
                ycs_lcd_draw_text(94U, y, pin_number, 12U, 0U, 0xFFFFU);
            } else {
                uint8_t name_length = 0U;
                while (name[name_length] != '\0') {
                    ++name_length;
                }
                if (scan_valid) {
                    ycs_lcd_fill_rect(156U, y, 42U, 16U, color);
                }
                ycs_lcd_draw_text(158U, y, display, 12U, foreground, color);
                ycs_lcd_draw_text((uint16_t)(232U - name_length * 8U),
                                  y - 2U, name, 16U, 0xFFFFU, 0U);
                ycs_lcd_draw_text(136U, y, pin_number, 12U, 0U, 0xFFFFU);
            }
        }
    }
    ycs_lcd_draw_han(90U, 263U, 0xA1U, 0xFDU, 16U, 0x2EE8U, 0U);
    ycs_lcd_draw_text(104U, 263U, "NEXT", 16U, 0x2EE8U, 0U);
    ycs_battery_draw();
}
