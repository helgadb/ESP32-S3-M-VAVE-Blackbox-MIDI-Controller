#include "midi_buttons.h"
#include "globals.h"
#include "midi_class_driver_txrx.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "power_management.h"
#include "midi_tx_router.h"

static bool midi_cmd_is_enabled_release(const uint8_t *cmd)
{
    if (!cmd) {
        return false;
    }
    if ((cmd[0] | cmd[1] | cmd[2] | cmd[3]) == 0) {
        return false; // 00000000 -> release desativado
    }
    // Exige status MIDI válido no byte 1 (ignora Program Change 0xC0 no release)
    uint8_t status = cmd[1];
    if ((status & 0x80) == 0) {
        return false;
    }
    if ((status & 0xF0) == 0xC0) {
        return false;
    }
    return true;
}

void init_midi_buttons(void)
{
    uint64_t button_mask = 0;
    for (int i = 0; i < BUTTONS_PER_PAGE; i++) {
        button_mask |= (1ULL << button_gpios[i]);
    }

    gpio_config_t io_conf = {
        .pin_bit_mask = button_mask,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    
    init_button_states();
}

static bool midi_cmd_is_non_zero(const uint8_t *cmd)
{
    return cmd && ((cmd[0] | cmd[1] | cmd[2] | cmd[3]) != 0);
}

static bool lp_is_off(const uint8_t *lp)
{
    return !midi_cmd_is_non_zero(lp);
}

static bool lp_is_default(const uint8_t *lp)
{
    return lp && (lp[0] == 0xFF);
}

void button_check_task(void *arg)
{
    init_midi_buttons();

    const uint32_t DEBOUNCE_DELAY_MS = 50;
    const uint32_t POST_HOLD_COOLDOWN_MS = 200;
    const uint32_t LONG_PRESS_MS_WITH_DEBOUNCE = LONG_PRESS_MS + DEBOUNCE_DELAY_MS;

    static bool debounced_state[BUTTONS_PER_PAGE] = {
        true, true, true, true, true, true, true, true, true, true
    };
    static uint8_t stable_count[BUTTONS_PER_PAGE] = {0};
    static uint32_t hold_cooldown_until_ms[BUTTONS_PER_PAGE] = {0};
    static bool in_tuner_mode = false;

    while (1) {
        uint32_t current_time_ms = xTaskGetTickCount() * portTICK_PERIOD_MS;

        for (int i = 0; i < BUTTONS_PER_PAGE; i++) {
            bool raw_state = gpio_get_level(button_gpios[i]);

            if (raw_state == debounced_state[i]) {
                stable_count[i] = 0;
            } else {
                stable_count[i]++;
                if (stable_count[i] < 4) {
                    last_button_states[i] = debounced_state[i];
                    continue;
                }
                stable_count[i] = 0;
            }

            bool current_state = raw_state;

            if (current_time_ms < hold_cooldown_until_ms[i]) {
                debounced_state[i] = current_state;
                last_button_states[i] = current_state;
                continue;
            }

            int abs_btn_idx = get_absolute_button_index(current_page, i);
            const uint8_t *lp = current_commands[abs_btn_idx].long_press_data;
            bool momentary_mode = lp_is_off(lp);

            // ===============================================
            // BORDA DE DESCIDA (Momentâneo: envia PRESS na hora)
            // ===============================================
            if (debounced_state[i] && !current_state) {
                button_press_start_ms[i] = current_time_ms;
                long_press_triggered[i] = false;

                update_cpu_activity_time();
                if (cpu_power_save_mode) {
                    set_cpu_full_performance_mode();
                }

                if (current_mode == MODE_NORMAL && momentary_mode) {
                    if (current_page < 8) {
                        active_preset_abs = abs_btn_idx;
                        const uint8_t *press = current_commands[abs_btn_idx].data;
                        if (midi_cmd_is_non_zero(press)) {
                            midi_tx_router_send((uint8_t *)press, 4);
                        }
                    } else if (i != 8 && i != 9) {
                        const uint8_t *press = current_commands[abs_btn_idx].data;
                        if (midi_cmd_is_non_zero(press)) {
                            midi_tx_router_send((uint8_t *)press, 4);
                        }
                    }
                }
            }

            // ===============================================
            // BORDA DE SUBIDA
            // ===============================================
            if (!debounced_state[i] && current_state) {
                uint32_t press_duration = current_time_ms - button_press_start_ms[i];

                if (long_press_triggered[i]) {
                    hold_cooldown_until_ms[i] = current_time_ms + POST_HOLD_COOLDOWN_MS;
                } else if (press_duration >= DEBOUNCE_DELAY_MS) {
                    extern void battery_restore_normal_screen(void);
                    battery_restore_normal_screen();

                    if (current_mode == MODE_NORMAL) {
                        if (current_button != i) {
                            current_button = i;
                            if (i < scroll_offset) {
                                scroll_offset = i;
                            } else if (i >= scroll_offset + VISIBLE_BUTTONS) {
                                scroll_offset = i - VISIBLE_BUTTONS + 1;
                            }
                        }
                        if (display_on) {
                            update_display_partial();
                        }

                        if (momentary_mode) {
                            // Modo momentâneo: só dispara RELEASE na subida (PRESS já saiu na descida)
                            if (current_page < 8) {
                                const uint8_t *rel = current_commands[abs_btn_idx].release_data;
                                if (midi_cmd_is_enabled_release(rel)) {
                                    midi_tx_router_send((uint8_t *)rel, 4);
                                }
                            } else {
                                int preset_abs_idx = current_page - 8;
                                if (i == 8 && preset_abs_idx > 0) {
                                    int target_preset_idx = preset_abs_idx - 1;
                                    active_preset_abs = target_preset_idx;
                                    set_page(8 + target_preset_idx);
                                    const uint8_t *press = current_commands[target_preset_idx].data;
                                    if (midi_cmd_is_non_zero(press)) midi_tx_router_send((uint8_t *)press, 4);
                                } else if (i == 9 && preset_abs_idx < 79) {
                                    int target_preset_idx = preset_abs_idx + 1;
                                    active_preset_abs = target_preset_idx;
                                    set_page(8 + target_preset_idx);
                                    const uint8_t *press = current_commands[target_preset_idx].data;
                                    if (midi_cmd_is_non_zero(press)) midi_tx_router_send((uint8_t *)press, 4);
                                } else if (i != 8 && i != 9) {
                                    const uint8_t *rel = current_commands[abs_btn_idx].release_data;
                                    if (midi_cmd_is_enabled_release(rel)) {
                                        midi_tx_router_send((uint8_t *)rel, 4);
                                    }
                                }
                            }
                        } else if (press_duration < LONG_PRESS_MS_WITH_DEBOUNCE) {
                            // Toque curto normal: PRESS + RELEASE
                            if (current_page < 8) {
                                const uint8_t *press = current_commands[abs_btn_idx].data;
                                const uint8_t *rel   = current_commands[abs_btn_idx].release_data;
                                active_preset_abs = abs_btn_idx;
                                if (midi_cmd_is_non_zero(press)) midi_tx_router_send((uint8_t *)press, 4);
                                if (midi_cmd_is_enabled_release(rel)) midi_tx_router_send((uint8_t *)rel, 4);
                            } else {
                                int preset_abs_idx = current_page - 8;
                                if (i == 8 && preset_abs_idx > 0) {
                                    int target_preset_idx = preset_abs_idx - 1;
                                    active_preset_abs = target_preset_idx;
                                    set_page(8 + target_preset_idx);
                                    const uint8_t *press = current_commands[target_preset_idx].data;
                                    const uint8_t *rel   = current_commands[target_preset_idx].release_data;
                                    if (midi_cmd_is_non_zero(press)) midi_tx_router_send((uint8_t *)press, 4);
                                    if (midi_cmd_is_enabled_release(rel)) midi_tx_router_send((uint8_t *)rel, 4);
                                } else if (i == 9 && preset_abs_idx < 79) {
                                    int target_preset_idx = preset_abs_idx + 1;
                                    active_preset_abs = target_preset_idx;
                                    set_page(8 + target_preset_idx);
                                    const uint8_t *press = current_commands[target_preset_idx].data;
                                    const uint8_t *rel   = current_commands[target_preset_idx].release_data;
                                    if (midi_cmd_is_non_zero(press)) midi_tx_router_send((uint8_t *)press, 4);
                                    if (midi_cmd_is_enabled_release(rel)) midi_tx_router_send((uint8_t *)rel, 4);
                                } else if (i != 8 && i != 9) {
                                    const uint8_t *press = current_commands[abs_btn_idx].data;
                                    const uint8_t *rel   = current_commands[abs_btn_idx].release_data;
                                    if (midi_cmd_is_non_zero(press)) midi_tx_router_send((uint8_t *)press, 4);
                                    if (midi_cmd_is_enabled_release(rel)) midi_tx_router_send((uint8_t *)rel, 4);
                                }
                            }
                        }
                    }
                }

                long_press_triggered[i] = false;
                button_press_start_ms[i] = 0;
            }

            // ===============================================
            // PRESSIONAMENTO LONGO (ignorado se OFF / momentâneo)
            // ===============================================
            if (!momentary_mode && !debounced_state[i] && !current_state && !long_press_triggered[i]) {
                uint32_t press_duration = current_time_ms - button_press_start_ms[i];

                if (press_duration >= LONG_PRESS_MS_WITH_DEBOUNCE) {
                    long_press_triggered[i] = true;
                    last_cpu_activity_time = xTaskGetTickCount();

                    if (current_mode == MODE_NORMAL) {
                        if (lp_is_default(lp)) {
                            if (i == 4) {
                                if (!in_tuner_mode) {
                                    uint8_t tuner_on[4] = {0x0B, 0xB0, 0x1C, 0x7F};
                                    midi_tx_router_send(tuner_on, sizeof(tuner_on));
                                    in_tuner_mode = true;
                                } else {
                                    uint8_t tuner_off[4] = {0x0B, 0xB0, 0x1C, 0x00};
                                    midi_tx_router_send(tuner_off, sizeof(tuner_off));
                                    in_tuner_mode = false;
                                }
                            } else if (current_page < 8) {
                                int target_page = -1;
                                switch (i) {
                                    case 0: target_page = 0; break;
                                    case 1: target_page = 1; break;
                                    case 2: target_page = 2; break;
                                    case 3: target_page = 3; break;
                                    case 5: target_page = 4; break;
                                    case 6: target_page = 5; break;
                                    case 7: target_page = 6; break;
                                    case 8: target_page = 7; break;
                                    case 9: {
                                        int preset_abs_idx = active_preset_abs;
                                        if (preset_abs_idx < 0) preset_abs_idx = 0;
                                        if (preset_abs_idx > 79) preset_abs_idx = 79;
                                        set_page(8 + preset_abs_idx);
                                        break;
                                    }
                                    default: break;
                                }
                                if (target_page != -1) set_page_and_button(target_page, current_button);
                            } else if (i == 9) {
                                int preset_abs_idx = current_page - 8;
                                active_preset_abs = preset_abs_idx;
                                set_page_and_button(preset_abs_idx / 10, preset_abs_idx % 10);
                            } else {
                                int target_page = -1;
                                switch (i) {
                                    case 0: target_page = 0; break;
                                    case 1: target_page = 1; break;
                                    case 2: target_page = 2; break;
                                    case 3: target_page = 3; break;
                                    case 5: target_page = 4; break;
                                    case 6: target_page = 5; break;
                                    case 7: target_page = 6; break;
                                    case 8: target_page = 7; break;
                                    default: break;
                                }
                                if (target_page != -1) set_page_and_button(target_page, current_button);
                            }
                        } else if (midi_cmd_is_non_zero(lp)) {
                            midi_tx_router_send((uint8_t *)lp, 4);
                        }
                    }
                }
            }

            debounced_state[i] = current_state;
            last_button_states[i] = current_state;
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}