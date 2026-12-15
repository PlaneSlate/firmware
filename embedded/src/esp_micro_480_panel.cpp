#if defined(PLANESLATE_MICRO_480)
#include "esp_micro_480_panel.hpp"
#include "esp_board.hpp"
#include <Arduino.h>
#include <driver/spi_master.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>
#include <sdkconfig.h>

#if !CONFIG_SPIRAM_XIP_FROM_PSRAM || !CONFIG_SPIRAM_FETCH_INSTRUCTIONS || !CONFIG_SPIRAM_RODATA || !CONFIG_LCD_RGB_ISR_IRAM_SAFE
#error The Micro 2.8C requires the rebuilt PSRAM XIP and cache-safe RGB SDK configuration.
#endif

namespace planeslate::esp::micro_480_board {
namespace {
struct Command {
    std::uint8_t code, count;
    std::uint8_t data[16];
    unsigned delay_ms=0;
};
// Register values and timings from Waveshare's 2.8C Arduino example:
// https://docs.waveshare.com/ESP32-S3-Touch-LCD-2.8C/Resources-And-Documents
constexpr Command commands[]={
    {0xFF,5,{0x77,0x01,0x00,0x00,0x13}},
    {0xEF,1,{0x08}},
    {0xFF,5,{0x77,0x01,0x00,0x00,0x10}},
    {0xC0,2,{0x3B,0x00}},
    {0xC1,2,{0x10,0x0C}},
    {0xC2,2,{0x07,0x0A}},
    {0xC7,1,{0x00}},
    {0xCC,1,{0x10}},
    {0xCD,1,{0x08}},
    {0xB0,16,{0x05,0x12,0x98,0x0E,0x0F,0x07,0x07,0x09,0x09,0x23,0x05,0x52,0x0F,0x67,0x2C,0x11}},
    {0xB1,16,{0x0B,0x11,0x97,0x0C,0x12,0x06,0x06,0x08,0x08,0x22,0x03,0x51,0x11,0x66,0x2B,0x0F}},
    {0xFF,5,{0x77,0x01,0x00,0x00,0x11}},
    {0xB0,1,{0x5D}},
    {0xB1,1,{0x3E}},
    {0xB2,1,{0x81}},
    {0xB3,1,{0x80}},
    {0xB5,1,{0x4E}},
    {0xB7,1,{0x85}},
    {0xB8,1,{0x20}},
    {0xC1,1,{0x78}},
    {0xC2,1,{0x78}},
    {0xD0,1,{0x88}},
    {0xE0,3,{0x00,0x00,0x02}},
    {0xE1,11,{0x06,0x30,0x08,0x30,0x05,0x30,0x07,0x30,0x00,0x33,0x33}},
    {0xE2,12,{0x11,0x11,0x33,0x33,0xF4,0x00,0x00,0x00,0xF4,0x00,0x00,0x00}},
    {0xE3,4,{0x00,0x00,0x11,0x11}},
    {0xE4,2,{0x44,0x44}},
    {0xE5,16,{0x0D,0xF5,0x30,0xF0,0x0F,0xF7,0x30,0xF0,0x09,0xF1,0x30,0xF0,0x0B,0xF3,0x30,0xF0}},
    {0xE6,4,{0x00,0x00,0x11,0x11}},
    {0xE7,2,{0x44,0x44}},
    {0xE8,16,{0x0C,0xF4,0x30,0xF0,0x0E,0xF6,0x30,0xF0,0x08,0xF0,0x30,0xF0,0x0A,0xF2,0x30,0xF0}},
    {0xE9,2,{0x36,0x01}},
    {0xEB,7,{0x00,0x01,0xE4,0xE4,0x44,0x88,0x40}},
    {0xED,16,{0xFF,0x10,0xAF,0x76,0x54,0x2B,0xCF,0xFF,0xFF,0xFC,0xB2,0x45,0x67,0xFA,0x01,0xFF}},
    {0xEF,6,{0x08,0x08,0x08,0x45,0x3F,0x54}},
    {0xFF,5,{0x77,0x01,0x00,0x00,0x00}},
    {0x11,0,{},120},
    {0x3A,1,{0x66}},
    {0x36,1,{0x00}},
    {0x35,1,{0x00}},
    {0x29,0,{}},
};

esp_lcd_panel_handle_t panel=nullptr;
std::uint16_t* frames[2]{};
SemaphoreHandle_t frame_complete=nullptr;
unsigned back_frame=1; // The RGB driver starts with frame 0.

bool send_word(spi_device_handle_t device,bool data,std::uint8_t value){
    spi_transaction_t transfer{};
    transfer.cmd=data;
    transfer.addr=value;
    return spi_device_polling_transmit(device,&transfer)==ESP_OK;
}

bool configure_controller(){
    // LCD command SPI shares its two wires with SDMMC. Release SPI before storage starts.
    if(!start_board_io()||!expander_output(lcd_reset|lcd_select|sd_data3,lcd_select|sd_data3))return false;
    delay(10);
    if(!expander_output(lcd_reset,lcd_reset))return false;
    delay(50);

    spi_bus_config_t bus{};
    bus.mosi_io_num=shared_data;
    bus.miso_io_num=-1;
    bus.sclk_io_num=shared_clock;
    bus.data2_io_num=bus.data3_io_num=bus.data4_io_num=bus.data5_io_num=bus.data6_io_num=bus.data7_io_num=-1;
    if(spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_DISABLED)!=ESP_OK)return false;

    spi_device_interface_config_t config{};
    config.command_bits=1;
    config.address_bits=8;
    config.mode=0;
    config.clock_speed_hz=40000000;
    config.spics_io_num=-1;
    config.queue_size=1;
    spi_device_handle_t device=nullptr;
    bool ok=spi_bus_add_device(SPI2_HOST,&config,&device)==ESP_OK;
    if(ok)ok=expander_output(lcd_select,0);
    if(ok){
        delay(10);
        for(const auto& command:commands){
            ok=send_word(device,false,command.code);
            for(unsigned i=0;ok&&i<command.count;++i)ok=send_word(device,true,command.data[i]);
            if(!ok)break;
            if(command.delay_ms)delay(command.delay_ms);
        }
    }

    const bool deselected=expander_output(lcd_select,lcd_select);
    if(device)spi_bus_remove_device(device);
    return spi_bus_free(SPI2_HOST)==ESP_OK&&deselected&&ok;
}

bool IRAM_ATTR on_frame_complete(esp_lcd_panel_handle_t,const esp_lcd_rgb_panel_event_data_t*,void* context){
    BaseType_t wake=pdFALSE;
    xSemaphoreGiveFromISR(static_cast<SemaphoreHandle_t>(context),&wake);
    return wake==pdTRUE;
}

}

const char* initialize_panel(){
    if(!configure_controller())return "Micro 2.8C display controller unavailable";

    esp_lcd_rgb_panel_config_t rgb{};
    rgb.clk_src=LCD_CLK_SRC_PLL240M;
    // A 12 MHz pixel clock and 16-line internal buffers allow roughly
    // 730 microseconds per DMA refill with these blanking timings.
    rgb.timings.pclk_hz=12000000;
    rgb.timings.h_res=rgb.timings.v_res=native_size;
    rgb.timings.hsync_pulse_width=8;
    rgb.timings.hsync_back_porch=10;
    rgb.timings.hsync_front_porch=50;
    rgb.timings.vsync_pulse_width=2;
    rgb.timings.vsync_back_porch=18;
    rgb.timings.vsync_front_porch=8;
    rgb.data_width=rgb.bits_per_pixel=16;
    rgb.num_fbs=2;
    constexpr unsigned bounce_lines=16;
    static_assert(native_size%(2*bounce_lines)==0);
    rgb.bounce_buffer_size_px=bounce_lines*native_size;
    rgb.dma_burst_size=64;
    rgb.hsync_gpio_num=38;
    rgb.vsync_gpio_num=39;
    rgb.de_gpio_num=40;
    rgb.pclk_gpio_num=41;
    rgb.disp_gpio_num=-1;
    constexpr int data_pins[]{5,45,48,47,21,14,13,12,11,10,9,46,3,8,18,17};
    for(unsigned i=0;i<16;++i)rgb.data_gpio_nums[i]=data_pins[i];
    rgb.flags.fb_in_psram=true;

    frame_complete=xSemaphoreCreateBinary();
    if(!frame_complete)return "Micro 2.8C display synchronization unavailable";
    esp_lcd_rgb_panel_event_callbacks_t events{};
    events.on_frame_buf_complete=on_frame_complete;
    void* front=nullptr;
    void* back=nullptr;
    if(esp_lcd_new_rgb_panel(&rgb,&panel)!=ESP_OK||
       esp_lcd_rgb_panel_get_frame_buffer(panel,2,&front,&back,static_cast<void**>(nullptr))!=ESP_OK||
       esp_lcd_rgb_panel_register_event_callbacks(panel,&events,frame_complete)!=ESP_OK||
       esp_lcd_panel_reset(panel)!=ESP_OK||esp_lcd_panel_init(panel)!=ESP_OK){
        if(panel){esp_lcd_panel_del(panel);panel=nullptr;}
        vSemaphoreDelete(frame_complete);
        frame_complete=nullptr;
        return "Micro 2.8C RGB display initialization failed";
    }
    frames[0]=static_cast<std::uint16_t*>(front);
    frames[1]=static_cast<std::uint16_t*>(back);
    return nullptr;
}

bool flush_frame(const std::uint16_t* pixels){
    auto* frame=frames[back_frame];
    constexpr unsigned limit=logical_size*pixel_unit;
    for(unsigned y=0;y<native_size;++y){
        auto* row=frame+y*native_size;
        auto point=panel_to_canvas(0,y);
        for(unsigned x=0;x<native_size;++x){
            const auto sx=static_cast<unsigned>(point.x);
            const auto sy=static_cast<unsigned>(point.y);
            row[x]=sx<limit&&sy<limit?pixels[(sy/pixel_unit)*logical_size+sx/pixel_unit]:0;
            point.x+=scaled_cos;
            point.y+=scaled_sin;
        }
    }
    if(esp_lcd_panel_draw_bitmap(panel,0,0,native_size,native_size,frame)!=ESP_OK)return false;

    // Drain any completion queued before the flip. The second completion also
    // covers a frame that was already being loaded when the new buffer was queued.
    xSemaphoreTake(frame_complete,0);
    if(xSemaphoreTake(frame_complete,pdMS_TO_TICKS(100))!=pdTRUE||
       xSemaphoreTake(frame_complete,pdMS_TO_TICKS(100))!=pdTRUE)return false;
    back_frame^=1;
    return true;
}
}
#endif
