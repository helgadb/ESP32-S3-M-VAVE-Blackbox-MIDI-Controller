#include "midi_storage.h"
#include "globals.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <stdio.h>
#include "esp_log.h"

void init_nvs(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
}

static void set_default_command(int btn, uint8_t *data, uint8_t *release_data) {
    if (btn < 80) {
        // Páginas de Presets (0 a 79) — PC não precisa de release
        data[0] = 0x0C;
        data[1] = 0xC0;
        data[2] = (uint8_t)btn;
        data[3] = 0x00;

        release_data[0] = 0x00;
        release_data[1] = 0x00;
        release_data[2] = 0x00;
        release_data[3] = 0x00;
    } else {
        // Páginas de Effect Change (80 a 879) — CCs com release zerado por default
        int eff_btn_in_page = btn % 10;
        data[3] = 0x00;
        release_data[0] = 0x00;
        release_data[1] = 0x00;
        release_data[2] = 0x00;
        release_data[3] = 0x00;

        switch (eff_btn_in_page) {
            case 0: data[0] = 0x0B; data[1] = 0xB0; data[2] = 0x00; data[3] = 0x00; break;
            case 1: data[0] = 0x0B; data[1] = 0xB0; data[2] = 0x02; data[3] = 0x00; break;
            case 2: data[0] = 0x0B; data[1] = 0xB0; data[2] = 0x03; data[3] = 0x00; break;
            case 3: data[0] = 0x0B; data[1] = 0xB0; data[2] = 0x28; data[3] = 0x7F; break;
            case 4: data[0] = 0x0B; data[1] = 0xB0; data[2] = 0x29; data[3] = 0x7F; break;
            case 5: data[0] = 0x0B; data[1] = 0xB0; data[2] = 0x04; data[3] = 0x00; break;
            case 6: data[0] = 0x0B; data[1] = 0xB0; data[2] = 0x01; data[3] = 0x00; break;
            case 7: data[0] = 0x0B; data[1] = 0xB0; data[2] = 0x05; data[3] = 0x00; break;
            case 8:
            case 9:
            default:
                data[0] = 0x00; data[1] = 0x00; data[2] = 0x00; data[3] = 0x00; break;
        }
    }

    int btn_in_page = btn % BUTTONS_PER_PAGE;
    bool use_default_lp = (btn < 80) || (btn_in_page == 9);

    if (use_default_lp) {
        // DEF (FF 00 00 00)
        current_commands[btn].long_press_data[0] = 0xFF;
        current_commands[btn].long_press_data[1] = 0x00;
        current_commands[btn].long_press_data[2] = 0x00;
        current_commands[btn].long_press_data[3] = 0x00;
    } else {
        // OFF (00 00 00 00)
        current_commands[btn].long_press_data[0] = 0x00;
        current_commands[btn].long_press_data[1] = 0x00;
        current_commands[btn].long_press_data[2] = 0x00;
        current_commands[btn].long_press_data[3] = 0x00;
    }
}

bool save_midi_page(int page)
{
    if (page < 0 || page >= TOTAL_PAGES) {
        return false;
    }

    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("midi_storage", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE("MIDI_NVS", "nvs_open falhou: %s", esp_err_to_name(err));
        return false;
    }

    char key[16];
    snprintf(key, sizeof(key), "pg_%d", page);

    size_t blob_size = BUTTONS_PER_PAGE * sizeof(midi_command_t);
    err = nvs_set_blob(nvs_handle, key, &current_commands[page * BUTTONS_PER_PAGE], blob_size);
    if (err != ESP_OK) {
        ESP_LOGE("MIDI_NVS", "nvs_set_blob(%s) falhou: %s", key, esp_err_to_name(err));
        nvs_close(nvs_handle);
        return false;
    }

    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE("MIDI_NVS", "nvs_commit falhou: %s", esp_err_to_name(err));
        nvs_close(nvs_handle);
        return false;
    }

    nvs_close(nvs_handle);
    ESP_LOGI("MIDI_NVS", "Pagina %d salva (%u bytes)", page, (unsigned)blob_size);
    return true;
}

bool load_midi_commands(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("midi_storage", NVS_READONLY, &nvs_handle);

    if (err != ESP_OK) {
        for (int btn = 0; btn < TOTAL_BUTTONS; btn++) {
            set_default_command(btn, current_commands[btn].data, current_commands[btn].release_data);
            snprintf(current_commands[btn].description, sizeof(current_commands[btn].description),
                     "V%d", btn + 1);
        }
        return false;
    }

    size_t expected_size = BUTTONS_PER_PAGE * sizeof(midi_command_t);
    bool all_loaded = true;

    for (int page = 0; page < TOTAL_PAGES; page++) {
        char key[16];
        snprintf(key, sizeof(key), "pg_%d", page);

        size_t actual_size = expected_size;
        err = nvs_get_blob(nvs_handle, key, &current_commands[page * BUTTONS_PER_PAGE], &actual_size);

        if (err != ESP_OK || actual_size != expected_size) {
            // Se a página ainda não foi salva como blob, carrega o padrão apenas para ela
            all_loaded = false;
            int base = page * BUTTONS_PER_PAGE;
            for (int i = 0; i < BUTTONS_PER_PAGE; i++) {
                int btn = base + i;
                set_default_command(btn, current_commands[btn].data, current_commands[btn].release_data);
                snprintf(current_commands[btn].description, sizeof(current_commands[btn].description),
                         "V%d", btn + 1);
            }
        }
    }

    nvs_close(nvs_handle);
    return all_loaded;
}

void save_midi_commands(void)
{
    // Salva apenas a página atual (mais rápido e evita desgaste desnecessário da flash)
    save_midi_page(current_page);
}

bool save_usb_mode(usb_operation_mode_t mode)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("midi_storage", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        return false;
    }

    err = nvs_set_u8(nvs_handle, "usb_mode", (uint8_t)mode);
    if (err != ESP_OK) {
        nvs_close(nvs_handle);
        return false;
    }

    err = nvs_commit(nvs_handle);
    nvs_close(nvs_handle);
    return err == ESP_OK;
}

usb_operation_mode_t load_usb_mode(void)
{
    nvs_handle_t nvs_handle;
    uint8_t mode_u8 = USB_MODE_HOST;

    esp_err_t err = nvs_open("midi_storage", NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        return USB_MODE_HOST;
    }

    err = nvs_get_u8(nvs_handle, "usb_mode", &mode_u8);
    nvs_close(nvs_handle);

    if (err == ESP_OK) {
        return (usb_operation_mode_t)mode_u8;
    }

    return USB_MODE_HOST;
}