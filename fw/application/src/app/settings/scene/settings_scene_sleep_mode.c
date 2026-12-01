#include "app_settings.h"
#include "settings.h"
#include "settings_scene.h"
#include "i18n/language.h"

enum settings_sleep_mode_menu_t {
    SETTINGS_SLEEP_MODE_MENU_DEFAULT,
    SETTINGS_SLEEP_MODE_MENU_ALT,
    SETTINGS_SLEEP_MODE_MENU_EXIT
};

static void settings_scene_sleep_mode_list_view_on_selected(mui_list_view_event_t event, mui_list_view_t *p_list_view,
                                                            mui_list_item_t *p_item) {
    app_settings_t *app = p_list_view->user_data;
    uint32_t selection = (uint32_t)p_item->user_data;
    settings_data_t *p_settings = settings_get_data();
    if (selection == SETTINGS_SLEEP_MODE_MENU_DEFAULT) {
        p_settings->fake_sleep_level = 0;
    } else if (selection == SETTINGS_SLEEP_MODE_MENU_ALT) {
        p_settings->fake_sleep_level = 1;
    }
    mui_scene_dispatcher_previous_scene(app->p_scene_dispatcher);
}

void settings_scene_sleep_mode_on_enter(void *user_data) {
    app_settings_t *app = user_data;
    mui_list_view_add_item(app->p_list_view, 0xe105, "Default",
                           (void *)SETTINGS_SLEEP_MODE_MENU_DEFAULT);
    mui_list_view_add_item(app->p_list_view, 0xe105, "Alternative",
                           (void *)SETTINGS_SLEEP_MODE_MENU_ALT);
    mui_list_view_add_item(app->p_list_view, 0xe069, getLangString(_L_BACK), (void *)SETTINGS_SLEEP_MODE_MENU_EXIT);

    mui_list_view_set_selected_cb(app->p_list_view, settings_scene_sleep_mode_list_view_on_selected);
    mui_view_dispatcher_switch_to_view(app->p_view_dispatcher, SETTINGS_VIEW_ID_MAIN);
}

void settings_scene_sleep_mode_on_exit(void *user_data) {
    app_settings_t *app = user_data;
    mui_list_view_set_selected_cb(app->p_list_view, NULL);
    mui_list_view_clear_items(app->p_list_view);
}
