#if defined(PLANESLATE_MICRO_466)
#include "esp_board.hpp"
#include "product.hpp"
#include "micro_466_board.hpp"
#include <Arduino.h>
#include <Wire.h>
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_io.h>
#include <algorithm>
#include <array>

namespace planeslate::esp {
namespace {
using namespace micro_466_board;
constexpr std::uint8_t touch_address=0x5a;
constexpr unsigned touch_report=0xd000;
bool io_ready=false;
std::string panel_status="AMOLED not initialized";
static_assert(product.width==product.height);

static_assert(pixel_at(465,466,360)==359 && pixel_at(359,360,466)==465);

void release_reset(int pin,unsigned settle_ms){
    pinMode(pin,OUTPUT);
    digitalWrite(pin,LOW);
    delay(10);
    digitalWrite(pin,HIGH);
    delay(settle_ms);
}

class Panel final : public ports::Display {
    esp_lcd_panel_io_handle_t io_=nullptr;
    SemaphoreHandle_t done_=nullptr;
    std::uint16_t* dma_=nullptr;
    bool ready_=false,attempted_=false,sleeping_=false;
    unsigned brightness_=80;

    static bool IRAM_ATTR color_complete(esp_lcd_panel_io_handle_t,esp_lcd_panel_io_event_data_t*,void* context){
        BaseType_t wake=pdFALSE;
        xSemaphoreGiveFromISR(static_cast<Panel*>(context)->done_,&wake);
        return wake==pdTRUE;
    }
    bool command(unsigned code,const void* data=nullptr,unsigned size=0){
        return esp_lcd_panel_io_tx_param(io_,0x02000000|(code<<8),data,size)==ESP_OK;
    }
    bool value(unsigned code,std::uint8_t data){return command(code,&data,1);}
    bool window(unsigned code,unsigned start,unsigned end){
        const std::uint8_t address[]={std::uint8_t(start>>8),std::uint8_t(start),std::uint8_t(end>>8),std::uint8_t(end)};
        return command(code,address,sizeof(address));
    }
    bool fail(const char* message){
        ready_=false;
        panel_status=message;
        Serial.println(message);
        return false;
    }
public:
    bool initialize() override {
        if(attempted_)return ready_;
        attempted_=true;
        if(display_enable>=0){
            pinMode(display_enable,OUTPUT);
            digitalWrite(display_enable,HIGH);
        }
        delay(20);
        release_reset(display_reset,200);
        spi_bus_config_t bus{};
        bus.sclk_io_num=display_clock;
        bus.data0_io_num=display_d0;bus.data1_io_num=display_d1;bus.data2_io_num=display_d2;bus.data3_io_num=display_d3;
        bus.data4_io_num=bus.data5_io_num=bus.data6_io_num=bus.data7_io_num=-1;
        bus.max_transfer_sz=native_size*rows_per_transfer*2;
        if(spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_CH_AUTO)!=ESP_OK)return fail("CO5300 QSPI bus unavailable");
        done_=xSemaphoreCreateBinary();
        dma_=static_cast<std::uint16_t*>(heap_caps_malloc(bus.max_transfer_sz,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
        if(!done_||!dma_)return fail("CO5300 transfer memory unavailable");

        esp_lcd_panel_io_spi_config_t config{};
        config.cs_gpio_num=display_cs;
        config.dc_gpio_num=-1;
        config.pclk_hz=40000000;
        config.trans_queue_depth=1;
        config.lcd_cmd_bits=32;
        config.lcd_param_bits=8;
        config.flags.quad_mode=1;
        config.on_color_trans_done=color_complete;
        config.user_ctx=this;
        if(esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(SPI2_HOST),&config,&io_)!=ESP_OK)
            return fail("CO5300 control channel unavailable");
        if(!command(0x11))return fail("CO5300 sleep-out failed");
        delay(120);
        // CO5300 uses RGB565 and a six-column offset on this module.
        if(!value(0xfe,0)||!value(0xc4,0x80)||!value(0x3a,0x55)||!value(0x36,0)||
           !value(0x53,0x20)||!value(0x51,0)||!command(0x20)||!command(0x29))
            return fail("CO5300 initialization failed");
        delay(10);
        ready_=true;
        panel_status="CO5300 AMOLED initialized";
        return true;
    }
    bool flush(unsigned x,unsigned y,unsigned width,unsigned height,const std::uint16_t* pixels) override {
        if(!ready_||!pixels||x||y||width!=product.width||height!=product.height)return false;
        if(sleeping_)return true;
        if(!window(0x2a,column_offset,column_offset+native_size-1))return fail("CO5300 column address failed");
        std::array<unsigned,native_size> columns{};
        for(unsigned col=0;col<native_size;++col)columns[col]=pixel_at(col,native_size,width);
        for(unsigned row=0;row<native_size;row+=rows_per_transfer){
            const auto count=std::min(rows_per_transfer,native_size-row);
            for(unsigned dy=0;dy<count;++dy){
                const auto* source=pixels+pixel_at(row+dy,native_size,height)*width;
                for(unsigned col=0;col<native_size;++col){
                    const auto color=source[columns[col]];
                    dma_[dy*native_size+col]=std::uint16_t((color>>8)|(color<<8));
                }
            }
            if(!window(0x2b,row,row+count-1)||
               esp_lcd_panel_io_tx_color(io_,0x32002c00,dma_,count*native_size*2)!=ESP_OK||
               xSemaphoreTake(done_,pdMS_TO_TICKS(500))!=pdTRUE)
                return fail("CO5300 framebuffer transfer failed");
        }
        return true;
    }
    void brightness(unsigned value_percent) override {
        brightness_=std::min(100u,value_percent);
        if(ready_&&!sleeping_)value(0x51,std::uint8_t(brightness_*255/100));
    }
    void sleep(bool enabled) override {
        if(sleeping_==enabled)return;
        sleeping_=enabled;
        if(ready_)value(0x51,enabled?0:std::uint8_t(brightness_*255/100));
    }
} panel;

class Touch final : public ports::Touch {
    bool ready_=false;
    ports::TouchSample last_{0,0,false,0,0};
public:
    bool begin(){
        if(!start_board_io())return false;
#if defined(PLANESLATE_MICRO_466_WAVESHARE)
        release_reset(touch_reset,50);
        pinMode(touch_interrupt,INPUT_PULLUP);
#else
        // No touch reset line; GPIO9 also belongs to the RTC. Poll over I2C.
#endif
        Wire.beginTransmission(touch_address);
        ready_=Wire.endTransmission()==0;
        return ready_;
    }
    std::optional<ports::TouchSample> read() override {
        if(!ready_)return {};
        Wire.beginTransmission(touch_address);
        Wire.write(touch_report>>8);
        Wire.write(touch_report&255);
        std::array<std::uint8_t,15> report{};
        if(Wire.endTransmission(false)!=0 || Wire.requestFrom(touch_address,report.size())!=report.size())return {};
        for(auto& byte:report)byte=Wire.read();
        Wire.beginTransmission(touch_address);
        Wire.write(touch_report>>8);
        Wire.write(touch_report&255);
        Wire.write(0xab);
        if(Wire.endTransmission()!=0||report[6]!=0xab)return {};

        ports::TouchSample sample=last_;
        sample.at=millis();
        sample.pressed=false;
        sample.contacts=0;
        const unsigned contacts=report[5]&0x7f;
        if(contacts<=2)for(unsigned i=0;i<contacts;++i){
            const auto* point=report.data()+(i?7:0);
            if((point[0]&15)!=6)continue;
            const unsigned x=(point[1]<<4)|(point[3]>>4);
            const unsigned y=(point[2]<<4)|(point[3]&15);
            if(x>=native_size||y>=native_size)continue;
            const int logical_x=touch_at(x,product.width);
            const int logical_y=touch_at(y,product.height);
            const unsigned id=point[0]>>4;
            if(sample.contacts++==0){sample.x=logical_x;sample.y=logical_y;sample.id=id;}
            else{sample.x2=logical_x;sample.y2=logical_y;sample.id2=id;}
        }
        if(sample.contacts==2&&sample.id>sample.id2){
            std::swap(sample.id,sample.id2);std::swap(sample.x,sample.x2);std::swap(sample.y,sample.y2);
        }
        sample.pressed=sample.contacts>0;
        last_=sample;
        return sample;
    }
} touch;
}

bool start_board_io(){
    if(!io_ready){io_ready=Wire.begin(i2c_sda,i2c_scl,400000);Wire.setTimeOut(20);}
    return io_ready;
}
ports::Display& board_display(){return panel;}
ports::Touch& board_touch(){return touch;}
bool start_board_touch(){
    if(touch.begin())return true;
    panel_status+="; CST9217 unavailable";
    return false;
}
const std::string& display_status(){return panel_status;}
}
#endif
