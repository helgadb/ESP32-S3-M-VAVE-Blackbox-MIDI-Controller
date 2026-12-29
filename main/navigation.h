#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <globals.h>

void init_navigation_buttons(void);
void navigation_button_task(void *arg);
void handle_navigation(void);
void increment_nibble(uint8_t *byte, int nibble);
void decrement_nibble(uint8_t *byte, int nibble);

void decode_bytes_to_fields(const uint8_t cmd[4], bool allow_default, midi_field_edit_t *out);
void encode_fields_to_bytes(const midi_field_edit_t *in, uint8_t out[4]);