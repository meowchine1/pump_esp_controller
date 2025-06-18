SET(SOURCES screens/ui_screenPump.c
    screens/ui_screenSettings.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    ui_events.c
    images/ui_img_battery_png.c
    images/ui_img_company_header_png.c
    images/ui_img_piston_tim_e_png.c
    images/ui_img_piston_tim_b_png.c
    images/ui_img_icn_settings_png.c
    images/ui_img_returnmain_png.c
    images/ui_img_start_png.c
    images/ui_img_stop_png.c
    images/ui_img_elong1sec_png.c
    images/ui_img_elong01sec_png.c
    images/ui_img_retraction1sec_png.c
    images/ui_img_retraction01sec_png.c
    images/ui_img_save_png.c
    fonts/ui_font_Consola_44.c
    fonts/ui_font_Consola_84.c)

add_library(ui ${SOURCES})
