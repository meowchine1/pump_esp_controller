SET(SOURCES screens/ui_Btm_Lift_OFF.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    ui_events.c
    images/ui_img_battery_png.c
    images/ui_img_company_header_png.c
    images/ui_img_piston_tim_e_png.c
    images/ui_img_piston_tim_b_png.c
    fonts/ui_font_Consola_44.c
    fonts/ui_font_Consola_84.c)

add_library(ui ${SOURCES})
