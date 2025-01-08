SET(SOURCES screens/ui_Btm_Lift_OFF.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    images/ui_img_wf_bt_bat_icon_png.c
    images/ui_img_company_header_png.c
    images/ui_img_temp_icon_png.c
    images/ui_img_butt_on_png.c
    images/ui_img_piston_tim_d_png.c
    images/ui_img_pointer_png.c
    images/ui_img_piston_tim_b_png.c
    images/ui_img_pointer_pressure_png.c
    images/ui_img_gti_logo350x30_png.c)

add_library(ui ${SOURCES})
