//midi_device_tx.c
#include "midi_device_tx.h"
#include "tinyusb.h"
#include "esp_log.h"

//static const char *TAG = "MIDI_DEVICE_TX";

bool midi_device_send(const uint8_t *data, size_t length)
{
    if (length == 4 && data[0] == 0xFF) {
        return false;
    }
    if (!data || length == 0) {
        return false;
    }
    if (length == 4 && (data[0] | data[1] | data[2] | data[3]) == 0) {
        return false;
    }

    if (!tud_midi_mounted()) {
        return false;
    }

    // Caso 1: já é um pacote USB-MIDI de 4 bytes (CIN no byte 0, status no byte 1)
    if (length == 4 && (data[1] & 0x80) != 0) {
        uint8_t pkt[4] = { data[0], data[1], data[2], data[3] };
        uint8_t status_type = data[1] & 0xF0;

        // Normaliza tamanho útil para evitar lixo no byte 3 de PC (0xC0)
        if (status_type == 0xC0 || status_type == 0xD0) {
            pkt[0] = (data[0] & 0xF0) | 0x0C;
            pkt[3] = 0x00;
        }
        return tud_midi_packet_write(pkt);
    }

    // Caso 2: stream MIDI bruto (2 ou 3 bytes conforme status)
    uint8_t status = data[0];
    size_t msg_len = length;
    if ((status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0) {
        msg_len = (length >= 2) ? 2 : length;
    } else if ((status & 0x80) != 0 && length > 3) {
        msg_len = 3;
    }

    uint32_t written = tud_midi_stream_write(0, data, msg_len);
    return (written == msg_len);
}
