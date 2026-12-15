#if defined(PLANESLATE_MICRO_240)
#include "esp_board.hpp"
#include "product.hpp"
#include "micro_240_board.hpp"
#include <Arduino.h>
#include <Wire.h>
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_gc9a01.h>
#include <algorithm>
#include <array>

namespace planeslate::esp {
namespace {
using namespace micro_240_board;
bool io_ready=false;
std::string panel_status="Spotpear Touch source-only port; not hardware tested";
static_assert(product.width==logical_size && product.height==logical_size);

class Panel final : public ports::Display {
    esp_lcd_panel_handle_t panel_=nullptr;
    esp_lcd_panel_io_handle_t io_=nullptr;
    SemaphoreHandle_t done_=nullptr;
    std::uint16_t* dma_=nullptr;
    bool attempted_=false,ready_=false,pwm_=false,sleeping_=false;
    unsigned brightness_=80;
    static bool IRAM_ATTR complete(esp_lcd_panel_io_handle_t,esp_lcd_panel_io_event_data_t*,void* context){
        BaseType_t wake=pdFALSE;
        xSemaphoreGiveFromISR(static_cast<Panel*>(context)->done_,&wake);
        return wake==pdTRUE;
    }
    bool fail(const char* detail){
        ready_=false;panel_status=detail;
        if(pwm_)ledcWrite(backlight,backlight_duty(0));
        Serial.println(detail);return false;
    }
public:
    bool initialize() override {
        if(attempted_)return ready_;
        attempted_=true;
        if(!start_board_io())return fail("Spotpear I2C unavailable");
        pwm_=ledcAttach(backlight,20000,10);
        if(!pwm_)return fail("Spotpear backlight unavailable");
        ledcWrite(backlight,backlight_duty(0));
        spi_bus_config_t bus{};
        bus.sclk_io_num=display_clock;bus.mosi_io_num=display_mosi;
        bus.miso_io_num=bus.quadwp_io_num=bus.quadhd_io_num=-1;
        bus.data4_io_num=bus.data5_io_num=bus.data6_io_num=bus.data7_io_num=-1;
        bus.max_transfer_sz=native_size*rows_per_transfer*2;
        if(spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_CH_AUTO)!=ESP_OK)return fail("GC9A01 SPI bus unavailable");
        done_=xSemaphoreCreateBinary();
        dma_=static_cast<std::uint16_t*>(heap_caps_malloc(bus.max_transfer_sz,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
        if(!done_||!dma_)return fail("GC9A01 transfer memory unavailable");
        esp_lcd_panel_io_spi_config_t io{};
        io.cs_gpio_num=display_cs;io.dc_gpio_num=display_dc;
        io.pclk_hz=40000000;io.trans_queue_depth=1;
        io.lcd_cmd_bits=8;io.lcd_param_bits=8;
        io.on_color_trans_done=complete;io.user_ctx=this;
        if(esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(SPI2_HOST),&io,&io_)!=ESP_OK)
            return fail("GC9A01 control channel unavailable");
        esp_lcd_panel_dev_config_t config{};
        config.reset_gpio_num=display_reset;
        config.rgb_ele_order=LCD_RGB_ELEMENT_ORDER_BGR;
        config.bits_per_pixel=16;
        if(esp_lcd_new_panel_gc9a01(io_,&config,&panel_)!=ESP_OK||
           esp_lcd_panel_reset(panel_)!=ESP_OK||esp_lcd_panel_init(panel_)!=ESP_OK||
           esp_lcd_panel_invert_color(panel_,true)!=ESP_OK||
           esp_lcd_panel_mirror(panel_,true,false)!=ESP_OK||
           esp_lcd_panel_disp_on_off(panel_,true)!=ESP_OK)return fail("GC9A01 initialization failed");
        ready_=true;panel_status="Spotpear GC9A01 initialized; hardware acceptance pending";
        return true;
    }
    bool flush(unsigned x,unsigned y,unsigned width,unsigned height,const std::uint16_t* pixels) override {
        if(!ready_||!pixels||x||y||width!=logical_size||height!=logical_size)return false;
        if(sleeping_)return true;
        for(unsigned y0=0;y0<native_size;y0+=rows_per_transfer){
            const unsigned n=std::min(rows_per_transfer,native_size-y0);
            for(unsigned dy=0;dy<n;++dy){
                const auto* row=pixels+scanout_at(y0+dy)*logical_size;
                for(unsigned dx=0;dx<native_size;++dx){
                    const auto color=row[scanout_at(dx)];
                    dma_[dy*native_size+dx]=std::uint16_t((color>>8)|(color<<8));
                }
            }
            if(esp_lcd_panel_draw_bitmap(panel_,0,y0,native_size,y0+n,dma_)!=ESP_OK||
               xSemaphoreTake(done_,pdMS_TO_TICKS(500))!=pdTRUE)return fail("GC9A01 display transfer failed");
        }
        return true;
    }
    void brightness(unsigned value) override {
        brightness_=std::min(100u,value);
        if(pwm_&&ready_&&!sleeping_)ledcWrite(backlight,backlight_duty(brightness_));
    }
    void sleep(bool enabled) override {
        sleeping_=enabled;
        if(pwm_)ledcWrite(backlight,backlight_duty(enabled||!ready_?0:brightness_));
    }
} panel;

class Touch final : public ports::Touch {
    bool ready_=false;
    ports::TouchSample last_{0,0,false,0,0};
    bool read_register(unsigned reg,std::uint8_t* data,unsigned size){
        Wire.beginTransmission(0x15);Wire.write(reg);
        if(Wire.endTransmission(false)!=0||Wire.requestFrom(std::uint8_t(0x15),std::uint8_t(size))!=size)return false;
        for(unsigned i=0;i<size;++i)data[i]=Wire.read();return true;
    }
public:
    bool begin(){
        if(!start_board_io())return false;
        pinMode(touch_interrupt,INPUT_PULLUP);pinMode(touch_reset,OUTPUT);
        digitalWrite(touch_reset,LOW);delay(5);digitalWrite(touch_reset,HIGH);delay(50);
        std::uint8_t id=0;
        if(!read_register(0xa3,&id,1)||id==0||id==255)return false;
        // Disable automatic controller sleep, so polling and wake-on-touch work.
        Wire.beginTransmission(0x15);Wire.write(0xfe);Wire.write(1);
        ready_=Wire.endTransmission()==0;
        Serial.printf("[spotpear-touch] CST816 ID=0x%02x ready=%d\n",id,int(ready_));
        return ready_;
    }
    std::optional<ports::TouchSample> read() override {
        if(!ready_)return {};
        std::array<std::uint8_t,6> data{};
        if(!read_register(0x02,data.data(),data.size()))return {};
        Point point{};
        last_.pressed=touch_point(data.data(),point);
        last_.contacts=last_.pressed?1:0;last_.at=millis();last_.id=0;
        if(last_.pressed){last_.x=point.x;last_.y=point.y;}
        // The existing UI applies the inverse of screen_rotation after this.
        return last_;
    }
} touch;
}
bool start_board_io(){
    if(!io_ready){
        pinMode(amplifier_enable,OUTPUT);digitalWrite(amplifier_enable,LOW);
        io_ready=Wire.begin(touch_sda,touch_scl,400000);Wire.setTimeOut(20);
    }
    return io_ready;
}
ports::Display& board_display(){return panel;}
ports::Touch& board_touch(){return touch;}
bool start_board_touch(){if(touch.begin())return true;panel_status+="; CST816 touch unavailable";return false;}
const std::string& display_status(){return panel_status;}
}
#endif
