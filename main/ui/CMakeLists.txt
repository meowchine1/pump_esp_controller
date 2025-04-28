SET(SOURCES screens/ui_Btm_Lift_OFF.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    ui_events.c
    images/ui_img_battery_png.c
    images/ui_img_company_header_png.c
    images/ui_img_piston_tim_e_png.c
    images/ui_img_piston_tim_b_png.c
    images/ui_img_bg3_png.c
    images/ui_img_650324143.c
    images/ui_img_569261595.c
    images/ui_img_gti_logo350x30_png.c
    images/ui_img_1916212264.c
    images/ui_img_1641366177.c
    images/ui_img_line19x4_png.c
    images/ui_img_81144197.c
    fonts/ui_font_Consola_44.c
    fonts/ui_font_Consola_84.c)

add_library(ui ${SOURCES})
