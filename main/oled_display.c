#include "oled_display.h"
#include "globals.h"
#include "ssd1306.h"
#include <string.h>

// Função pública para desenhar número grande em standby
// Função pública para desenhar número grande em standby
void draw_big_number_standby(void)
{
    if (!display_initialized) return;
    
    // Limpar TODO o display
    ssd1306_clear_screen(&dev, false);
    for (int page = 0; page < dev._pages; page++) {
        memset(dev._page[page]._segs, 0, 128);
    }
    
    char num_str[16];
    if (current_page < 8) {
        snprintf(num_str, sizeof(num_str), "%d", current_page);
    } else {
        int preset_num = (current_page - 8) + 1;
        if (preset_num < 10) {
            snprintf(num_str, sizeof(num_str), "0%d", preset_num);
        } else {
            snprintf(num_str, sizeof(num_str), "%d", preset_num);
        }
    }
    
    int text_len = strlen(num_str);
    int start_page = (dev._pages - 6) / 2;  
    
    char spaced_text[10];
    if (text_len == 1) {
        spaced_text[0] = ' ';
        spaced_text[1] = num_str[0];
        spaced_text[2] = '\0';
    } else if (text_len == 2) {
        spaced_text[0] = num_str[0];
        spaced_text[1] = num_str[1];
        spaced_text[2] = '\0';
    } else {
        // Para 3 dígitos (ex: 80)
        strcpy(spaced_text, num_str);
    }
    
    ssd1306_display_text_x6(&dev, start_page, spaced_text, strlen(spaced_text), false);
    ssd1306_show_buffer(&dev);
}

void init_oled(void)
{
    i2c_master_init(&dev, I2C_SDA_GPIO, I2C_SCL_GPIO, I2C_RESET_GPIO);
    ssd1306_init(&dev, OLED_WIDTH, OLED_HEIGHT);
    ssd1306_clear_screen(&dev, false);
    ssd1306_contrast(&dev, 0xff);
    display_initialized = true;
    update_display_partial();
}

static void format_cmd_row(char *out, char tag, const uint8_t *cmd,
                           bool active, int byte_idx, int nibble_idx)
{
    char *p = out;
    *p++ = active ? '>' : ' ';
    *p++ = tag; // 'P' (1-Press) ou 'R' (2-Release)
    *p++ = ':';

    for (int b = 0; b < 4; b++) {
        uint8_t hi = "0123456789ABCDEF"[cmd[b] >> 4];
        uint8_t lo = "0123456789ABCDEF"[cmd[b] & 0x0F];

        if (active && b == byte_idx) {
            if (nibble_idx == 0) {
                *p++ = '['; *p++ = hi; *p++ = ']'; *p++ = lo;
            } else {
                *p++ = hi; *p++ = '['; *p++ = lo; *p++ = ']';
            }
        } else {
            *p++ = hi; *p++ = lo;
        }
    }
    while (p < out + 16) *p++ = ' ';
    out[16] = '\0';
}

void update_display_partial(void)
{
    if (!display_on) return;
    if (!display_initialized) return;

    switch (current_mode) {
        case MODE_NORMAL:
        {
            char top_line[32]; // Aumentado para 32 para acomodar a margem de segurança do compilador
            memset(top_line, ' ', sizeof(top_line) - 1);
            top_line[sizeof(top_line) - 1] = '\0';
            
            if (current_page < 8) {
                snprintf(top_line, sizeof(top_line), "Bat:%3d%% Pg:%d/7", g_battery_percent, current_page);
            } else {
                int preset_idx = current_page - 8;
                int preset_num = preset_idx + 1;
                if (preset_num < 10) {
                    snprintf(top_line, sizeof(top_line), "Bat:%3d%% Ef:0%d", g_battery_percent, preset_num);
                } else {
                    snprintf(top_line, sizeof(top_line), "Bat:%3d%% Ef:%d", g_battery_percent, preset_num);
                }
            }
            
            // Garante exatamente 16 caracteres preenchidos com espaços (eliminando qualquer "lixo")
            for(int k = 0; k < 16; k++) {
                if(top_line[k] == '\0') top_line[k] = ' ';
            }
            top_line[16] = '\0';

            ssd1306_display_text(&dev, 0, top_line, 16, false);
            ssd1306_display_text(&dev, 1, "----------------", 16, false);

            int start_btn = current_page * BUTTONS_PER_PAGE;
            for (int i = 0; i < VISIBLE_BUTTONS; i++) {
                int button_index = scroll_offset + i;
                char button_line[17];

                if (button_index < BUTTONS_PER_PAGE) {
                    int absolute_btn = start_btn + button_index;
                    int physical_btn_num = button_index + 1;
                    
                    // Preenche a linha inteira de botões com espaços para evitar lixo de memória
                    memset(button_line, ' ', 16);
                    button_line[16] = '\0';

                    char *btn_ptr = button_line;
                    *btn_ptr++ = (button_index == current_button) ? '>' : ' ';
                    *btn_ptr++ = 'B';
                    if (physical_btn_num >= 10) {
                        *btn_ptr++ = '1';
                        *btn_ptr++ = '0';
                    } else {
                        *btn_ptr++ = '0' + physical_btn_num;
                        *btn_ptr++ = ' ';
                    }
                    *btn_ptr++ = ':';
                    
                    for (int j = 0; j < 4; j++) {
                        uint8_t byte = current_commands[absolute_btn].data[j];
                        *btn_ptr++ = "0123456789ABCDEF"[byte >> 4];
                        *btn_ptr++ = "0123456789ABCDEF"[byte & 0x0F];
                    }
                    
                    ssd1306_display_text(&dev, 2 + i, button_line, 16, false);
                } else {
                    ssd1306_display_text(&dev, 2 + i, "                ", 16, false);
                }
            }
            char footer[17];
            const char *mode_tag = (current_usb_mode == USB_MODE_DEVICE) ? "DEV" : "HST";
            snprintf(footer, sizeof(footer), "*Edit       %s", mode_tag);
            footer[16] = '\0';
            ssd1306_display_text(&dev, 7, footer, 16, false);
            break;
        }

        case MODE_EDIT:
        {
            if (!edit_initialized) {
                char title[17];
                char tmp[32];
                int btn_num = current_button + 1;
                if (btn_num < 1) btn_num = 1;
                if (btn_num > 99) btn_num = 99;

                memset(title, ' ', 16);
                title[16] = '\0';

                if (current_page < 8) {
                    int pg = (current_page < 0) ? 0 : current_page;
                    snprintf(tmp, sizeof(tmp), "B%02d Pg%d/7", btn_num, pg);
                } else {
                    int preset_num = (current_page - 8) + 1;
                    if (preset_num < 1) preset_num = 1;
                    if (preset_num > 80) preset_num = 80;
                    snprintf(tmp, sizeof(tmp), "Ef%02d B%02d", preset_num, btn_num);
                }
                size_t len = strlen(tmp);
                if (len > 16) len = 16;
                memcpy(title, tmp, len);

                ssd1306_display_text(&dev, 0, title, 16, false);
                ssd1306_display_text(&dev, 1, "----------------", 16, false);

                if (edit_screen == EDIT_SCREEN_MENU) {                    
                    ssd1306_display_text(&dev, 6, "Up/Dn:Select    ", 16, false);
                    ssd1306_display_text(&dev, 7, "*:Enter #:Back  ", 16, false);                    
                } else if (edit_screen == EDIT_SCREEN_FIELD_4LINE) {
                    ssd1306_display_text(&dev, 6, "*:Line #:Save   ", 16, false);
                    ssd1306_display_text(&dev, 7, "Hold#:Cancel    ", 16, false);
                } else {
                    ssd1306_display_text(&dev, 4, "                ", 16, false);
                    ssd1306_display_text(&dev, 5, "Up/Dn:Change    ", 16, false);
                    ssd1306_display_text(&dev, 6, "*:Nxt H*:Ln #:Sv", 16, false);
                    ssd1306_display_text(&dev, 7, "Hold#:Cancel    ", 16, false);
                }
                edit_initialized = true;
            }

            if (edit_screen == EDIT_SCREEN_MENU) {
                const char *labels[4] = { "PRESS     ", "RELEASE   ", "LONG PRESS", "RAW       " };
                for (int m = 0; m < 4; m++) {
                    char line[32];
                    snprintf(line, sizeof(line), "%c %-14s", (edit_menu_selection == m) ? '>' : ' ', labels[m]);
                    line[16] = '\0';
                    ssd1306_display_text(&dev, 2 + m, line, 16, false);
                }
            } else if (edit_screen == EDIT_SCREEN_FIELD_4LINE) {
                const char *type_str = (edit_fields.type == FIELD_CMD_OFF)     ? "OFF" :
                                    (edit_fields.type == FIELD_CMD_PC)      ? "PC " :
                                    (edit_fields.type == FIELD_CMD_CC)      ? "CC " : "DEF";
                char l0[32], l1[32], l2[32], l3[32];
                snprintf(l0, sizeof(l0), "%cTIPO: %-9s", (edit_field_line == 0) ? '>' : ' ', type_str);
                snprintf(l1, sizeof(l1), "%cCH  : %02d      ", (edit_field_line == 1) ? '>' : ' ', edit_fields.channel);
                snprintf(l2, sizeof(l2), "%cNUM : %03d     ", (edit_field_line == 2) ? '>' : ' ', edit_fields.number);
                snprintf(l3, sizeof(l3), "%cVAL : %03d     ", (edit_field_line == 3) ? '>' : ' ', edit_fields.value);
                l0[16] = l1[16] = l2[16] = l3[16] = '\0';
                ssd1306_display_text(&dev, 2, l0, 16, false);
                ssd1306_display_text(&dev, 3, l1, 16, false);
                ssd1306_display_text(&dev, 4, l2, 16, false);
                ssd1306_display_text(&dev, 5, l3, 16, false);
            } else {
                char row1[17], row2[17], row3[17];
                format_cmd_row(row1, 'P', edit_command.data, edit_line_index == 0, edit_byte_index, edit_nibble_index);
                format_cmd_row(row2, 'R', edit_command.release_data, edit_line_index == 1, edit_byte_index, edit_nibble_index);
                format_cmd_row(row3, 'L', edit_command.long_press_data, edit_line_index == 2, edit_byte_index, edit_nibble_index);
                ssd1306_display_text(&dev, 2, row1, 16, false);
                ssd1306_display_text(&dev, 3, row2, 16, false);
                ssd1306_display_text(&dev, 4, row3, 16, false);
            }
            break;
        }
    }
    
    ssd1306_show_buffer(&dev);
}