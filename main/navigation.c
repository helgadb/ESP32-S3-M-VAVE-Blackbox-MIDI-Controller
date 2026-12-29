#include "navigation.h"
#include "globals.h"
#include "ssd1306.h"
#include <string.h>
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "power_management.h"
#include "midi_storage.h"

static uint8_t *get_edit_slot_ptr(int slot)
{
    if (slot == 1) return edit_command.release_data;
    if (slot == 2) return edit_command.long_press_data;
    return edit_command.data;
}

void init_navigation_buttons(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << BTN_UP_GPIO) | (1ULL << BTN_DOWN_GPIO) |
                       (1ULL << BTN_HASH_GPIO) | (1ULL << BTN_STAR_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
}

void increment_nibble(uint8_t *byte, int nibble) {
    if (nibble == 0) {
        uint8_t high_nibble = (*byte >> 4) & 0x0F;
        high_nibble = (high_nibble + 1) & 0x0F;
        *byte = (high_nibble << 4) | (*byte & 0x0F);
    } else {
        uint8_t low_nibble = (*byte & 0x0F);
        low_nibble = (low_nibble + 1) & 0x0F;
        *byte = (*byte & 0xF0) | low_nibble;
    }
}

void decrement_nibble(uint8_t *byte, int nibble) {
    if (nibble == 0) {
        uint8_t high_nibble = (*byte >> 4) & 0x0F;
        high_nibble = (high_nibble - 1) & 0x0F;
        *byte = (high_nibble << 4) | (*byte & 0x0F);
    } else {
        uint8_t low_nibble = (*byte & 0x0F);
        low_nibble = (low_nibble - 1) & 0x0F;
        *byte = (*byte & 0xF0) | low_nibble;
    }
}

static bool is_lp_off(const uint8_t cmd[4])
{
    return (cmd[0] == 0x00 && cmd[1] == 0x00 && cmd[2] == 0x00 && cmd[3] == 0x00);
}

static bool is_lp_default(const uint8_t cmd[4])
{
    return (cmd[0] == 0xFF);
}

void decode_bytes_to_fields(const uint8_t cmd[4], bool allow_default, midi_field_edit_t *out)
{
    uint8_t status = cmd[1];
    uint8_t msg = status & 0xF0;

    out->channel = (uint8_t)((status & 0x0F) + 1);
    if (out->channel < 1 || out->channel > 16) out->channel = 1;

    if (allow_default && is_lp_default(cmd)) {
        out->type = FIELD_CMD_DEFAULT;
        out->number = 0;
        out->value = 0;
    } else if (is_lp_off(cmd)) {
        out->type = FIELD_CMD_OFF;
        out->number = 0;
        out->value = 0;
    } else if (msg == 0xC0) {
        out->type = FIELD_CMD_PC;
        out->number = (uint8_t)(cmd[2] & 0x7F);
        out->value = 0;
    } else {
        out->type = FIELD_CMD_CC;
        out->number = (uint8_t)(cmd[2] & 0x7F);
        out->value = (uint8_t)(cmd[3] & 0x7F);
    }
}

void encode_fields_to_bytes(const midi_field_edit_t *in, uint8_t out[4])
{
    uint8_t ch = (in->channel < 1) ? 0 : (uint8_t)((in->channel - 1) & 0x0F);

    switch (in->type) {
        case FIELD_CMD_DEFAULT:
            out[0] = 0xFF; out[1] = 0x00; out[2] = 0x00; out[3] = 0x00;
            break;
        case FIELD_CMD_OFF:
            out[0] = 0x00; out[1] = 0x00; out[2] = 0x00; out[3] = 0x00;
            break;
        case FIELD_CMD_PC:
            out[0] = 0x0C; out[1] = (uint8_t)(0xC0 | ch);
            out[2] = (uint8_t)(in->number & 0x7F); out[3] = 0x00;
            break;
        case FIELD_CMD_CC:
        default:
            out[0] = 0x0B; out[1] = (uint8_t)(0xB0 | ch);
            out[2] = (uint8_t)(in->number & 0x7F); out[3] = (uint8_t)(in->value & 0x7F);
            break;
    }
}

static void adjust_field_value(int delta)
{
    int max_type = (edit_target_slot == 2) ? FIELD_CMD_DEFAULT : FIELD_CMD_CC;
    switch (edit_field_line) {
        case 0: {
            int t = (int)edit_fields.type + delta;
            if (t < 0) {
                t = max_type;
            } else if (t > max_type) {
                t = 0;
            }
            edit_fields.type = (field_cmd_type_t)t;
            break;
        }
        case 1: {
            int ch = (int)edit_fields.channel + delta;
            if (ch < 1) {
                ch = 16;
            } else if (ch > 16) {
                ch = 1;
            }
            edit_fields.channel = (uint8_t)ch;
            break;
        }
        case 2: {
            int n = (int)edit_fields.number + delta;
            if (n < 0) {
                n = 127;
            } else if (n > 127) {
                n = 0;
            }
            edit_fields.number = (uint8_t)n;
            break;
        }
        case 3: {
            int v = (int)edit_fields.value + delta;
            if (v < 0) {
                v = 127;
            } else if (v > 127) {
                v = 0;
            }
            edit_fields.value = (uint8_t)v;
            break;
        }
        default:
            break;
    }
    encode_fields_to_bytes(&edit_fields, get_edit_slot_ptr(edit_target_slot));
}

void handle_navigation(void)
{
    bool current_up = gpio_get_level(BTN_UP_GPIO);
    bool current_down = gpio_get_level(BTN_DOWN_GPIO);
    bool current_hash = gpio_get_level(BTN_HASH_GPIO);
    bool current_star = gpio_get_level(BTN_STAR_GPIO);

    if ((last_up_state && !current_up) ||
        (last_down_state && !current_down) ||
        (last_hash_state && !current_hash) ||
        (last_star_state && !current_star)) {

        // Botões de navegação: atualiza AMBOS os timers
        update_cpu_activity_time();
        update_display_activity_time();  // Isso acorda o display!

        extern void battery_restore_normal_screen(void);
        battery_restore_normal_screen();
    }

    if (last_up_state && !current_up) {
        switch (current_mode) {
            case MODE_NORMAL:
                if (current_button > 0) {
                    current_button--;
                    if (current_button < scroll_offset) {
                        scroll_offset = current_button;
                    }
                    update_display_partial();
                }
                break;

            case MODE_EDIT:
                if (edit_screen == EDIT_SCREEN_MENU) {
                    edit_menu_selection = (edit_menu_selection + 3) % 4;
                    update_display_partial();
                } else if (edit_screen == EDIT_SCREEN_FIELD_4LINE) {
                    adjust_field_value(+1);
                    update_display_partial();
                } else {
                    uint8_t *target = get_edit_slot_ptr(edit_line_index);
                    increment_nibble(&target[edit_byte_index], edit_nibble_index);
                    update_display_partial();
                }
                break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    if (last_down_state && !current_down) {
        switch (current_mode) {
            case MODE_NORMAL:
                if (current_button < BUTTONS_PER_PAGE - 1) {
                    current_button++;
                    if (current_button >= scroll_offset + VISIBLE_BUTTONS) {
                        scroll_offset = current_button - VISIBLE_BUTTONS + 1;
                    }
                    update_display_partial();
                }
                break;

            case MODE_EDIT:
                if (edit_screen == EDIT_SCREEN_MENU) {
                    edit_menu_selection = (edit_menu_selection + 1) % 4;
                    update_display_partial();
                } else if (edit_screen == EDIT_SCREEN_FIELD_4LINE) {
                    adjust_field_value(-1);
                    update_display_partial();
                } else {
                    uint8_t *target = get_edit_slot_ptr(edit_line_index);
                    decrement_nibble(&target[edit_byte_index], edit_nibble_index);
                    update_display_partial();
                }
                break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    if (last_star_state && !current_star) {
        switch (current_mode) {
            case MODE_NORMAL:
                current_mode = MODE_EDIT;
                edit_screen = EDIT_SCREEN_MENU;
                edit_menu_selection = 0;
                edit_target_slot = 0;
                edit_field_line = 0;
                edit_line_index = 0;
                edit_byte_index = 0;
                edit_nibble_index = 0;
                {
                    int abs_index = get_absolute_button_index(current_page, current_button);
                    memcpy(edit_command.data, current_commands[abs_index].data, sizeof(edit_command.data));
                    memcpy(edit_command.release_data, current_commands[abs_index].release_data, sizeof(edit_command.release_data));
                    memcpy(edit_command.long_press_data, current_commands[abs_index].long_press_data, sizeof(edit_command.long_press_data));
                }
                edit_initialized = false;
                update_display_partial();
                break;

            case MODE_EDIT:
                if (edit_screen == EDIT_SCREEN_MENU) {
                    if (edit_menu_selection == 0) {
                        edit_target_slot = 0;
                        edit_field_line = 0;
                        decode_bytes_to_fields(edit_command.data, false, &edit_fields);
                        edit_screen = EDIT_SCREEN_FIELD_4LINE;
                    } else if (edit_menu_selection == 1) {
                        edit_target_slot = 1;
                        edit_field_line = 0;
                        decode_bytes_to_fields(edit_command.release_data, false, &edit_fields);
                        edit_screen = EDIT_SCREEN_FIELD_4LINE;
                    } else if (edit_menu_selection == 2) {
                        edit_target_slot = 2;
                        edit_field_line = 0;
                        decode_bytes_to_fields(edit_command.long_press_data, true, &edit_fields);
                        edit_screen = EDIT_SCREEN_FIELD_4LINE;
                    } else {
                        edit_line_index = 0;
                        edit_byte_index = 0;
                        edit_nibble_index = 0;
                        edit_screen = EDIT_SCREEN_RAW;
                    }
                    edit_initialized = false;
                    update_display_partial();
                } else if (edit_screen == EDIT_SCREEN_FIELD_4LINE) {
                    edit_field_line = (edit_field_line + 1) % 4;
                    update_display_partial();
                } else {
                    uint32_t press_start_time = xTaskGetTickCount();
                    bool hold_triggered = false;

                    while (!gpio_get_level(BTN_STAR_GPIO)) {
                        if ((xTaskGetTickCount() - press_start_time) > pdMS_TO_TICKS(1000)) {
                            edit_line_index = (edit_line_index + 1) % 3;
                            edit_byte_index = 0;
                            edit_nibble_index = 0;
                            hold_triggered = true;
                            update_display_partial();
                            vTaskDelay(pdMS_TO_TICKS(300));
                            break;
                        }
                        vTaskDelay(pdMS_TO_TICKS(50));
                    }

                    if (!hold_triggered && (xTaskGetTickCount() - press_start_time) <= pdMS_TO_TICKS(1000)) {
                        if (edit_nibble_index == 0) {
                            edit_nibble_index = 1;
                        } else {
                            edit_nibble_index = 0;
                            edit_byte_index = (edit_byte_index + 1) % 4;
                        }
                        update_display_partial();
                    }
                }
                break;

            default:
                break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    if (last_hash_state && !current_hash) {
        switch (current_mode) {
            case MODE_NORMAL:
                if (current_button != 0) {
                    current_button = 0;
                    scroll_offset = 0;
                    update_display_partial();
                }
                break;

            case MODE_EDIT:
                if (edit_screen == EDIT_SCREEN_MENU) {
                    current_mode = MODE_NORMAL;
                    edit_initialized = false;
                    update_display_partial();
                } else {
                    uint32_t press_start_time = xTaskGetTickCount();
                    bool canceled = false;

                    while (!gpio_get_level(BTN_HASH_GPIO)) {
                        if ((xTaskGetTickCount() - press_start_time) > pdMS_TO_TICKS(1000)) {
                            current_mode = MODE_NORMAL;
                            edit_initialized = false;
                            canceled = true;
                            update_display_partial();
                            vTaskDelay(pdMS_TO_TICKS(300));
                            break;
                        }
                        vTaskDelay(pdMS_TO_TICKS(50));
                    }

                    if (!canceled && (xTaskGetTickCount() - press_start_time) <= pdMS_TO_TICKS(1000)) {
                        int abs_index = get_absolute_button_index(current_page, current_button);
                        memcpy(current_commands[abs_index].data, edit_command.data, sizeof(edit_command.data));
                        memcpy(current_commands[abs_index].release_data, edit_command.release_data, sizeof(edit_command.release_data));
                        memcpy(current_commands[abs_index].long_press_data, edit_command.long_press_data, sizeof(edit_command.long_press_data));
                        save_midi_commands();
                        current_mode = MODE_NORMAL;
                        edit_initialized = false;
                        update_display_partial();
                    }
                }
                break;

            default:
                break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    last_up_state = current_up;
    last_down_state = current_down;
    last_hash_state = current_hash;
    last_star_state = current_star;
}

void navigation_button_task(void *arg)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();

    while (1) {
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(50));
        handle_navigation();
    }
}