#include "gui/pages/gui_sd_info.h"

#include "storage.h"
#include <stdio.h>

#define SD_INFO_KB_PER_MB 1024U
#define SD_INFO_KB_PER_GB (SD_INFO_KB_PER_MB * 1024U)

static lv_obj_t *sd_info_screen;
static lv_obj_t *total_value;
static lv_obj_t *free_value;
static lv_obj_t *used_value;
static lv_obj_t *fs_type_value;
static lv_obj_t *status_label;

static const char *gui_sd_info_fs_name(BYTE fs_type) {
  switch (fs_type) {
  case FS_FAT12:
    return "FAT12";
  case FS_FAT16:
    return "FAT16";
  case FS_FAT32:
    return "FAT32";
  case FS_EXFAT:
    return "exFAT";
  default:
    return "Unknown";
  }
}

static void gui_sd_info_format_size(char *text, size_t size, uint32_t kb) {
  if (kb >= SD_INFO_KB_PER_GB) {
    uint32_t whole = kb / SD_INFO_KB_PER_GB;
    uint32_t hundredths =
        ((kb % SD_INFO_KB_PER_GB) * 100U) / SD_INFO_KB_PER_GB;
    snprintf(text, size, "%lu.%02lu GB", (unsigned long)whole,
             (unsigned long)hundredths);
  } else {
    snprintf(text, size, "%lu MB",
             (unsigned long)(kb / SD_INFO_KB_PER_MB));
  }
}

static void gui_sd_info_clear(void) {
  lv_label_set_text(total_value, "--");
  lv_label_set_text(free_value, "--");
  lv_label_set_text(used_value, "--");
  lv_label_set_text(fs_type_value, "--");
}

static void gui_sd_info_update(void) {
  const storage_card_info_t *info = storage_info_result();
  if (info->failed) {
    gui_sd_info_clear();
    lv_label_set_text(status_label, "SD card unavailable");
    return;
  }

  lv_label_set_text(fs_type_value, gui_sd_info_fs_name(info->fs_type));
  char text[24];
  gui_sd_info_format_size(text, sizeof text, info->total_kb);
  lv_label_set_text(total_value, text);
  gui_sd_info_format_size(text, sizeof text, info->free_kb);
  lv_label_set_text(free_value, text);
  gui_sd_info_format_size(text, sizeof text, info->total_kb - info->free_kb);
  lv_label_set_text(used_value, text);
  lv_label_set_text(status_label, "SD card ready");
}

static void gui_sd_info_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_sd_info_enter(lv_event_t *event) {
  (void)event;
  gui_sd_info_clear();
  lv_label_set_text(status_label, "Reading SD card...");
  if (!storage_request_info()) {
    lv_label_set_text(status_label, "Unable to start SD card read");
  }
}

void gui_sd_info_ready(void) {
  if (lv_screen_active() != sd_info_screen) {
    return;
  }
  gui_sd_info_update();
}

void gui_sd_info_create(lv_obj_t *screen, lv_obj_t *home) {
  sd_info_screen = screen;
  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_sd_info_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "SD Info");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

  static const char *const names[] = {"File system", "Total", "Free", "Used"};
  lv_obj_t **values[] = {&fs_type_value, &total_value, &free_value, &used_value};
  for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
    int32_t y = 65 + (int32_t)i * 36;

    lv_obj_t *name = lv_label_create(screen);
    lv_label_set_text(name, names[i]);
    lv_obj_set_pos(name, 14, y);

    *values[i] = lv_label_create(screen);
    lv_label_set_text(*values[i], "--");
    lv_obj_set_width(*values[i], 130);
    lv_obj_set_style_text_align(*values[i], LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(*values[i], 96, y);
  }

  status_label = lv_label_create(screen);
  lv_obj_set_width(status_label, 216);
  lv_obj_set_style_text_align(status_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 225);
  lv_label_set_text(status_label, "Open to read SD card");

  lv_obj_add_event_cb(screen, gui_sd_info_enter, LV_EVENT_SCREEN_LOAD_START,
                      NULL);
}
