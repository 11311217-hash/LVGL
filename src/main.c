/**
 * @file main.c
 *
 */

/*********************
 *      INCLUDES
 *********************/

#ifndef _DEFAULT_SOURCE
  #define _DEFAULT_SOURCE /* needed for usleep() */
#endif

#include <stdlib.h>
#include <stdio.h>
#ifdef _MSC_VER
  #include <Windows.h>
#else
  #include <unistd.h>
  #include <pthread.h>
#endif
#include "lvgl/lvgl.h"
#include "lvgl/examples/lv_examples.h"
#include "lvgl/demos/lv_demos.h"
#include <SDL.h>

#include "hal/hal.h"

/*********************
 *      DEFINES
 *********************/

/**********************
 *      TYPEDEFS
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

#if LV_USE_OS != LV_OS_FREERTOS

//提早宣告
void create_pomodoro_ui(void);


int main(int argc, char **argv)
{
  (void)argc; /*Unused*/
  (void)argv; /*Unused*/

  /*Initialize LVGL*/
  lv_init();

  /*Initialize the HAL (display, input devices, tick) for LVGL*/
  sdl_hal_init(640, 480);

  /* Run the default demo */
  /* To try a different demo or example, replace this with one of: */
  /* - lv_demo_benchmark(); */
  /* - lv_demo_stress(); */
  /* - lv_example_label_1(); */
  lv_example_ffmpeg_2();
  /* - etc. */
  //lv_demo_widgets();
  //lv_example_freetype_1();
  //create_pomodoro_ui();



  while(1) {
    /* Periodically call the lv_task handler.
     * It could be done in a timer interrupt or an OS task too.*/
    uint32_t sleep_time_ms = lv_timer_handler();
    if(sleep_time_ms == LV_NO_TIMER_READY){
	sleep_time_ms =  LV_DEF_REFR_PERIOD;
    }
#ifdef _MSC_VER
    Sleep(sleep_time_ms);
#else
    usleep(sleep_time_ms * 1000);
#endif
  }

  return 0;
}


#endif

/**********************
 *   STATIC FUNCTIONS
 **********************/

#if LV_USE_FREETYPE

#if LV_FREETYPE_USE_LVGL_PORT
    #define PATH_PREFIX "A:"
#else
    #define PATH_PREFIX "./"
#endif
#endif



//  (全域) 變數
static lv_obj_t *time_label;  //顯示時間文字
static lv_obj_t *start_pause_btn_label; //顯示開始按鈕文字
static lv_timer_t *pomodoro_timer; // 用來存放計時器
static lv_obj_t *arc; //圓弧進度條
static lv_obj_t *status_label; // 顯示 "工作" 或 "休息" 狀態文字

// 1. 定義工作和休息的秒數
static const uint32_t WORK_DURATION = 25 * 60 / 60  ;
static const uint32_t BREAK_DURATION = 5 * 60   ;
// 2. 用一個 enum 來定義狀態
typedef enum {
    PHASE_WORK,
    PHASE_BREAK
} pomodoro_phase_t;

static pomodoro_phase_t current_phase = PHASE_WORK;  // 定義目前階段

// 「狀態變數」與「核心計時器」
static uint32_t remaining_seconds = WORK_DURATION ; // 總共 25 分鐘
static bool is_running = false;               // 目前是否正在計時






// 提早宣告函式
static void timer_callback(lv_timer_t *timer);
static void reset_event_cb(lv_event_t *e);
static void start_pause_event_cb(lv_event_t *e);
static void value_changed_event_cb(lv_event_t * e);

//  UI 初始化函式
void create_pomodoro_ui(void) {
    /*Create a font*/
    lv_font_t * font = lv_freetype_font_create(PATH_PREFIX "lvgl/examples/libs/freetype/NotoSerifCJK-Regular.ttc",
                                               LV_FREETYPE_FONT_RENDER_MODE_BITMAP,
                                               24,
                                               LV_FREETYPE_FONT_STYLE_NORMAL);

    /*Create style with the new font*/
    static lv_style_t style;
    lv_style_init(&style);
    lv_style_set_text_font(&style, font);
    lv_style_set_text_align(&style, LV_TEXT_ALIGN_CENTER);

    lv_obj_t *screen = lv_scr_act();

    // 建立狀態標籤 ("工作" / "休息")
    status_label = lv_label_create(screen);
    lv_obj_add_style(status_label, &style, 0);
    lv_label_set_text(status_label, "工作");
    lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 20); // 位置：螢幕頂部中央

    // 建立時間顯示標籤
    time_label = lv_label_create(screen);
    lv_label_set_text(time_label, "25:00");
    lv_obj_set_style_text_font(time_label, &lv_font_montserrat_32, 0); // 特殊字體(不支援中文)
    lv_obj_align(time_label, LV_ALIGN_CENTER, 0, -30); // 放在螢幕中央偏上

    // 建立 "開始/暫停" 按鈕
    lv_obj_t *start_pause_btn = lv_btn_create(screen);
    lv_obj_align(start_pause_btn, LV_ALIGN_CENTER, -60, 60); // 位置

    // 建立按鈕上的文字
    start_pause_btn_label = lv_label_create(start_pause_btn);
    lv_obj_add_style(start_pause_btn_label, &style, 0);
    lv_label_set_text(start_pause_btn_label, "開始");
    lv_obj_center(start_pause_btn_label);

    //  建立 "重設" 按鈕
    lv_obj_t *reset_btn = lv_btn_create(screen);
    lv_obj_align(reset_btn, LV_ALIGN_CENTER, 60, 60);  // 位置

    lv_obj_t *reset_label = lv_label_create(reset_btn);
    lv_obj_add_style(reset_label, &style, 0);
    lv_label_set_text(reset_label, "重設");
    lv_obj_center(reset_label);


    arc = lv_arc_create(lv_screen_active());
    lv_obj_set_size(arc, 150, 210);
    lv_arc_set_rotation(arc, 135);
    lv_arc_set_bg_angles(arc, 0, 270);
    lv_obj_center(arc);

    // 移除使用者互動
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);

    // 最小值 0 (秒)
    // 最大值 1500 (秒)
    lv_arc_set_range(arc, 0, WORK_DURATION);

    // 4. 設定初始值為 1500 max
    lv_arc_set_value(arc, WORK_DURATION);


    // 4. 建立核心計時器 (lv_timer)
    //    - timer_callback 是每 1000ms (1秒) 要執行的函式
    //    - NULL 是可以傳遞給回呼函式的參數，這邊不用
    pomodoro_timer = lv_timer_create(timer_callback, 1000, NULL);

    // 建立後立刻暫停它，等待使用者按下「開始」
    lv_timer_pause(pomodoro_timer);

    //按鈕事件的呼叫
    lv_obj_add_event_cb(start_pause_btn, start_pause_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(reset_btn, reset_event_cb, LV_EVENT_CLICKED, NULL);
}



// 計時器每秒會呼叫的函式
static void timer_callback(lv_timer_t *timer) {
    // 1. 檢查是否在運作 (雖然 timer 暫停時不會進來)
    if (!is_running) {
        return;
    }

    // 2. 倒數
    if (remaining_seconds > 0) {
        remaining_seconds--;

        // 3. 將秒數格式化成 "MM:SS" (分鐘:秒鐘)
        uint32_t minutes = remaining_seconds / 60;
        uint32_t seconds = remaining_seconds % 60;

        // 4. 更新 time_label 的文字
        //    lv_label_set_text_fmt 會像 printf 一樣格式化文字
        lv_label_set_text_fmt(time_label, "%02u:%02u", minutes, seconds);

        // Arc 範圍 0 到 1500
        // 顯示「已經過了多少秒」
        lv_arc_set_value(arc, remaining_seconds);

    } else {
        // 5. 時間到！
        is_running = false;
        lv_timer_pause(pomodoro_timer); // 停止計時器


        // 判斷目前是什麼階段
        if (current_phase == PHASE_WORK) {
            // --- 工作結束，切換到休息 ---
            current_phase = PHASE_BREAK;
            remaining_seconds = BREAK_DURATION;

            lv_label_set_text(status_label, "休息");
            lv_label_set_text_fmt(time_label, "%02u:%02u", BREAK_DURATION / 60, BREAK_DURATION % 60);
            lv_label_set_text(start_pause_btn_label, "開始休息");

            // 更新 Arc 的範圍和數值
            lv_arc_set_range(arc, 0, BREAK_DURATION);
            lv_arc_set_value(arc, BREAK_DURATION);

        } else {
            // --- 休息結束，切換回工作 ---
            current_phase = PHASE_WORK;
            remaining_seconds = WORK_DURATION;

            lv_label_set_text(status_label, "工作");
            lv_label_set_text_fmt(time_label, "%02u:%02u", WORK_DURATION / 60, WORK_DURATION % 60);
            lv_label_set_text(start_pause_btn_label, "開始"); // 或 "開始工作"

            // 更新 Arc 的範圍和數值
            lv_arc_set_range(arc, 0, WORK_DURATION);
            lv_arc_set_value(arc, WORK_DURATION);
        }

    }
}


// "開始/暫停" 按鈕的事件
static void start_pause_event_cb(lv_event_t *e) {
    // 1. 翻轉「是否在運作」的狀態
    is_running = !is_running;

    if (is_running) {
        // 2. 如果是「開始」
        lv_timer_resume(pomodoro_timer); // 讓計時器「恢復運作」
        lv_label_set_text(start_pause_btn_label, "暫停"); // 更新按鈕文字
    } else {
        // 3. 如果是「暫停」
        lv_timer_pause(pomodoro_timer); // 讓計時器「暫停」
        lv_label_set_text(start_pause_btn_label, "繼續"); // 更新按鈕文字
    }
}


// "重設" 按鈕的事件
static void reset_event_cb(lv_event_t *e) {
    // 1. 停止計時器
    is_running = false;
    lv_timer_pause(pomodoro_timer);

    // 2. 恢復所有狀態到初始值
    current_phase = PHASE_WORK; // 設定為工作階段
    remaining_seconds = WORK_DURATION;
    lv_label_set_text(time_label, "25:00");
    lv_label_set_text(status_label, "工作"); // 重設狀態標籤
    lv_label_set_text(start_pause_btn_label, "開始");

    lv_arc_set_range(arc, 0, WORK_DURATION);
    lv_arc_set_value(arc, WORK_DURATION);
}
