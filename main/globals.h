#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "ssd1306.h"

#define BUTTONS_PER_PAGE 10
#define TOTAL_PAGES 88
#define TOTAL_BUTTONS (BUTTONS_PER_PAGE * TOTAL_PAGES)
#define VISIBLE_BUTTONS 5
#define LOW_BATTERY_THRESHOLD 20

#define LONG_PRESS_MS 500
#define PAGE_UP_BUTTON_IDX 9
#define PAGE_DOWN_BUTTON_IDX 4

extern const int button_gpios[BUTTONS_PER_PAGE];

extern const int BTN_UP_GPIO;
extern const int BTN_DOWN_GPIO;
extern const int BTN_HASH_GPIO;
extern const int BTN_STAR_GPIO;

extern const int I2C_SDA_GPIO;
extern const int I2C_SCL_GPIO;
extern const int I2C_RESET_GPIO;
extern const int OLED_WIDTH;
extern const int OLED_HEIGHT;

typedef struct {
    uint8_t data[4];
    uint8_t release_data[4];
    uint8_t long_press_data[4];
    char description[20];
} midi_command_t;

typedef enum {
    MODE_NORMAL,
    MODE_EDIT
} menu_mode_t;

typedef enum {
    EDIT_SCREEN_MENU = 0,     // Submenu: PRESS, RELEASE, LONG PRESS, RAW
    EDIT_SCREEN_FIELD_4LINE,  // 4 linhas: Tipo, Canal, Num, Val
    EDIT_SCREEN_RAW           // Edição hexadecimal original (P/R/L + nibbles)
} edit_screen_t;

typedef enum {
    FIELD_CMD_OFF = 0,
    FIELD_CMD_PC,
    FIELD_CMD_CC,
    FIELD_CMD_DEFAULT
} field_cmd_type_t;

typedef struct {
    field_cmd_type_t type;
    uint8_t channel; // 1..16
    uint8_t number;  // 0..127
    uint8_t value;   // 0..127
} midi_field_edit_t;

extern midi_command_t current_commands[TOTAL_BUTTONS];

extern int current_page;
extern int current_button;
extern menu_mode_t current_mode;
extern int edit_byte_index;
extern int edit_nibble_index;
extern SSD1306_t dev;
extern bool display_initialized;
extern int edit_line_index; // 0 = linha 1 (press), 1 = linha 2 (release)
extern midi_command_t edit_command;
extern int scroll_offset;
extern bool edit_initialized;

extern bool last_button_states[BUTTONS_PER_PAGE];
extern uint32_t button_press_start_ms[BUTTONS_PER_PAGE];
extern bool long_press_triggered[BUTTONS_PER_PAGE];

extern bool last_up_state;
extern bool last_down_state;
extern bool last_hash_state;
extern bool last_star_state;

extern uint32_t last_cpu_activity_time;
extern uint32_t last_display_activity_time;
extern bool display_on;
extern bool cpu_power_save_mode;
extern uint8_t g_battery_percent;

extern edit_screen_t edit_screen;
extern int edit_menu_selection;      // 0 = PRESS, 1 = RELEASE, 2 = RAW
extern int edit_target_slot; // 0 = data (press), 1 = release_data, 2 = long_press_data
extern int edit_field_line;          // 0 = Tipo, 1 = Canal, 2 = Num, 3 = Val
extern midi_field_edit_t edit_fields;

void update_display_partial(void);
void save_midi_commands(void);
bool load_midi_commands(void);

bool midi_driver_ready_for_tx(void);
bool midi_send_data(const uint8_t *data, size_t length);

int get_absolute_button_index(int page, int button);
void change_page(int delta);
void init_button_states(void);
void draw_page_number_standby(void);
void update_screen_by_state(void);
void set_page_and_button(int new_page, int new_button);
void set_page(int new_page);
extern int active_preset_abs; // 0..79 (preset realmente selecionado por press curto)