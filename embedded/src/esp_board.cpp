#if !defined(PLANESLATE_MICRO_466) && !defined(PLANESLATE_MICRO_240)
#include "esp_mini_diagnostics.hpp"
#include "esp_board.hpp"
#include "product.hpp"
#include "esp_micro_480_panel.hpp"
#include <Arduino.h>
#include <Wire.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_heap_caps.h>
#include <cstring>
#include <algorithm>
#if defined(PLANESLATE_MICRO) && !defined(PLANESLATE_MICRO_480)
#include <driver/spi_master.h>
#include <esp_lcd_st77916.h>
#include <micro_init.hpp>
#elif !defined(PLANESLATE_MICRO)
#include <esp_lcd_mipi_dsi.h>
#include <esp_ldo_regulator.h>
#if defined(PLANESLATE_PLUS)
#include "plus_init.hpp"
#else
#include <mini_init.hpp>
#endif
#endif
namespace planeslate::esp {
namespace {
SemaphoreHandle_t expander_mutex=nullptr;
bool io_ready=false;
std::string panel_status="Display not initialized";
constexpr int backlight=
#if defined(PLANESLATE_MICRO_480)
micro_480_board::backlight;
#elif defined(PLANESLATE_MICRO)
5;
#else
26;
#endif
// Mini's backlight input is active low; Micro's is active high.
constexpr unsigned backlight_duty(unsigned percent){
    const auto duty=percent*1023/100;
#if defined(PLANESLATE_MINI)
    return 1023-duty;
#else
    return duty;
#endif
}
class Panel final: public ports::Display {
    esp_lcd_panel_io_handle_t io_=nullptr;
    esp_lcd_panel_handle_t panel_=nullptr;
    bool ready_=false,pwm_=false,failed_=false,asleep_=false;
    unsigned brightness_=80;
#if defined(PLANESLATE_MICRO) && !defined(PLANESLATE_MICRO_480)
    bool spi_=false;
    SemaphoreHandle_t done_=nullptr;
    std::uint16_t* transfer_=nullptr;
    static bool IRAM_ATTR complete(esp_lcd_panel_io_handle_t,esp_lcd_panel_io_event_data_t*,void* context){BaseType_t wake=pdFALSE;xSemaphoreGiveFromISR(static_cast<Panel*>(context)->done_,&wake);return wake==pdTRUE;}
#elif !defined(PLANESLATE_MICRO)
    esp_lcd_dsi_bus_handle_t bus_=nullptr;
    esp_ldo_channel_handle_t power_=nullptr;
#if defined(PLANESLATE_PLUS)
    std::uint16_t* portrait_=nullptr;
#elif defined(PLANESLATE_MINI)
    void* scanout_[2]{};
    SemaphoreHandle_t frame_complete_=nullptr;
    unsigned next_scanout_=1;
    static bool IRAM_ATTR frame_complete(esp_lcd_panel_handle_t,esp_lcd_dpi_panel_event_data_t*,void* context){
        BaseType_t wake=pdFALSE;
        xSemaphoreGiveFromISR(static_cast<Panel*>(context)->frame_complete_,&wake);
        return wake==pdTRUE;
    }
#endif
#endif
    bool fail(const char* message){panel_status=message;failed_=true;ready_=false;if(pwm_)ledcWrite(backlight,backlight_duty(0));
#if defined(PLANESLATE_PLUS)
        Serial.printf("[plus-display] initialization/transfer failed: %s\n",message);
#endif
        return false;}
public:
    bool initialize() override {
        if(ready_)return true;
        if(failed_)return false; // No automatic reinitialization of a partially initialized bus.
        pwm_=ledcAttach(backlight,
#if defined(PLANESLATE_PLUS)
            5000,
#else
            20000,
#endif
            10);if(!pwm_)return fail("Backlight initialization failed");ledcWrite(backlight,backlight_duty(0));
#if defined(PLANESLATE_PLUS)
        Serial.println("[plus-panel] backlight PWM attached");Serial.flush();
#endif
#if defined(PLANESLATE_MICRO_480)
        static_assert(product.width==micro_480_board::logical_size&&product.height==product.width);
        if(const char* error=micro_480_board::initialize_panel())return fail(error);
#elif defined(PLANESLATE_MICRO)
        if(!start_board_io()||!expander_output(2,0))return fail("Display reset unavailable");delay(10);
        if(!expander_output(2,2))return fail("Display reset unavailable");delay(50);
        spi_bus_config_t bus{};bus.data0_io_num=46;bus.data1_io_num=45;bus.sclk_io_num=40;bus.data2_io_num=42;bus.data3_io_num=41;
        bus.data4_io_num=bus.data5_io_num=bus.data6_io_num=bus.data7_io_num=-1;bus.max_transfer_sz=360*12*2;
        if(spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_CH_AUTO)!=ESP_OK)return fail("Display QSPI bus failed");spi_=true;
        esp_lcd_panel_io_spi_config_t cfg{};cfg.cs_gpio_num=21;cfg.dc_gpio_num=-1;cfg.pclk_hz=5000000;cfg.trans_queue_depth=1;
        cfg.lcd_cmd_bits=32;cfg.lcd_param_bits=8;cfg.flags.quad_mode=1;
        if(esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(SPI2_HOST),&cfg,&io_)!=ESP_OK)return fail("Display QSPI control failed");
        std::uint8_t id[4]{};auto read=esp_lcd_panel_io_rx_param(io_,0x0b000400,id,sizeof(id));
        if(read!=ESP_OK||id[0]!=0||id[2]!=0x7f||id[3]!=0x7f||(id[1]!=0x7f&&id[1]!=0x02))return fail("Unrecognized Micro panel ID; inspect hardware");
        esp_lcd_panel_io_del(io_);io_=nullptr;
        done_=xSemaphoreCreateBinary();transfer_=static_cast<std::uint16_t*>(heap_caps_malloc(360*12*2,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
        if(!done_||!transfer_)return fail("Display transfer memory unavailable");
        cfg.pclk_hz=80000000;cfg.on_color_trans_done=complete;cfg.user_ctx=this;
        if(esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(SPI2_HOST),&cfg,&io_)!=ESP_OK)return fail("Display QSPI data failed");
        static st77916_lcd_init_cmd_t init[sizeof(panel_reference::commands)/sizeof(panel_reference::commands[0])];
        for(unsigned i=0;i<sizeof(init)/sizeof(init[0]);++i){const auto& c=panel_reference::commands[i];init[i]={c.command,c.data,c.size,c.delay_ms};}
        st77916_vendor_config_t vendor{};vendor.flags.use_qspi_interface=1;
        if(id[1]==2){vendor.init_cmds=init;vendor.init_cmds_size=sizeof(init)/sizeof(init[0]);}
        esp_lcd_panel_dev_config_t config{};config.reset_gpio_num=-1;config.rgb_ele_order=LCD_RGB_ELEMENT_ORDER_RGB;
        config.data_endian=LCD_RGB_DATA_ENDIAN_BIG;config.bits_per_pixel=16;config.vendor_config=&vendor;
        if(esp_lcd_new_panel_st77916(io_,&config,&panel_)!=ESP_OK||esp_lcd_panel_reset(panel_)!=ESP_OK||esp_lcd_panel_init(panel_)!=ESP_OK||esp_lcd_panel_disp_on_off(panel_,true)!=ESP_OK)return fail("Micro panel initialization failed");
#else
        esp_ldo_channel_config_t power{};power.chan_id=3;power.voltage_mv=2500;
        if(esp_ldo_acquire_channel(&power,&power_)!=ESP_OK)return fail("DSI power unavailable");
#if defined(PLANESLATE_PLUS)
        Serial.println("[plus-panel] DSI power acquired");Serial.flush();
#endif
        pinMode(27,OUTPUT);
#if defined(PLANESLATE_PLUS)
        // LCD-5 BSP sets reset_active_high=1. Leaving GPIO27 HIGH holds the
        // panel in reset even though the host can queue DSI commands.
        digitalWrite(27,HIGH);delay(10);digitalWrite(27,LOW);delay(120);
        Serial.printf("[plus-panel] active-high reset released; GPIO27=%d\n",digitalRead(27));Serial.flush();
#else
        digitalWrite(27,LOW);delay(10);digitalWrite(27,HIGH);delay(120);
#endif
        esp_lcd_dsi_bus_config_t bus{};bus.bus_id=0;bus.num_data_lanes=2;
#if defined(PLANESLATE_PLUS)
        bus.lane_bit_rate_mbps=700;
#else
        bus.lane_bit_rate_mbps=1500;
#endif
        // Zero selects the IDF clock appropriate to the compiled silicon revision.
        if(esp_lcd_new_dsi_bus(&bus,&bus_)!=ESP_OK)return fail("DSI bus failed");
#if defined(PLANESLATE_PLUS)
        Serial.println("[plus-panel] DSI bus created");Serial.flush();
#endif
        esp_lcd_dbi_io_config_t io{};io.lcd_cmd_bits=8;io.lcd_param_bits=8;
        if(esp_lcd_new_panel_io_dbi(bus_,&io,&io_)!=ESP_OK)return fail("DSI control failed");
#if defined(PLANESLATE_PLUS)
        Serial.println("[plus-panel] DBI control created");Serial.flush();
#endif
        esp_lcd_dpi_panel_config_t dpi{};dpi.dpi_clk_src=MIPI_DSI_DPI_CLK_SRC_DEFAULT;dpi.dpi_clock_freq_mhz=80;
        dpi.pixel_format=LCD_COLOR_PIXEL_FORMAT_RGB565;dpi.num_fbs=1;
        dpi.video_timing.h_size=800;dpi.video_timing.v_size=800;dpi.video_timing.hsync_pulse_width=20;dpi.video_timing.hsync_back_porch=20;dpi.video_timing.hsync_front_porch=40;
        dpi.video_timing.vsync_pulse_width=4;dpi.video_timing.vsync_back_porch=12;dpi.video_timing.vsync_front_porch=24;
#if defined(PLANESLATE_MINI)
        dpi.num_fbs=2;
#endif
#if defined(PLANESLATE_PLUS)
        dpi.dpi_clock_freq_mhz=58;
        dpi.video_timing.h_size=720;dpi.video_timing.v_size=1280;
        dpi.video_timing.vsync_back_porch=10;
        portrait_=static_cast<std::uint16_t*>(heap_caps_malloc(720*1280*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        if(!portrait_)return fail("Plus scanout memory unavailable");
        Serial.println("[plus-panel] portrait buffer allocated; creating DPI");Serial.flush();
#endif
        // CPU copy is synchronous: the caller can immediately reuse its buffer.
        dpi.flags.use_dma2d=false;
        if(esp_lcd_new_panel_dpi(bus_,&dpi,&panel_)!=ESP_OK)return fail("DSI framebuffer unavailable");
#if defined(PLANESLATE_MINI)
        frame_complete_=xSemaphoreCreateBinary();
        esp_lcd_dpi_panel_event_callbacks_t events{};
        events.on_frame_buf_complete=frame_complete;
        if(!frame_complete_||esp_lcd_dpi_panel_get_frame_buffer(panel_,2,&scanout_[0],&scanout_[1])!=ESP_OK||
           esp_lcd_dpi_panel_register_event_callbacks(panel_,&events,this)!=ESP_OK)return fail("Mini display buffer setup failed");
#endif
#if defined(PLANESLATE_PLUS)
        Serial.println("[plus-panel] DPI created; sending HX8394 commands");Serial.flush();
        for(const auto& c:plus_panel::commands){
            // DCS SLPOUT/DISPON have no payload. The HX8394 component driver
            // uses size 0; the Arduino example table contains a dummy 0 byte.
            const unsigned count=(c.command==0x11||c.command==0x29)?0:c.size;
            Serial.printf("[plus-panel] command 0x%02x bytes=%u\n",c.command,count);Serial.flush();
            if(esp_lcd_panel_io_tx_param(io_,c.command,c.data,count)!=ESP_OK)return fail("Plus HX8394 command failed");
            vTaskDelay(pdMS_TO_TICKS(std::max(1u,c.delay_ms)));
        }
        Serial.println("[plus-panel] commands complete; initializing DPI");Serial.flush();
#else
        for(const auto& c:panel_reference::commands){if(esp_lcd_panel_io_tx_param(io_,c.command,c.data,c.size)!=ESP_OK)return fail("Mini panel command failed");if(c.delay_ms)delay(c.delay_ms);}
#endif
        if(esp_lcd_panel_init(panel_)!=ESP_OK)return fail("Mini panel initialization failed");
#endif
        ready_=true;panel_status="Display initialized; physical validation pending";return true;
    }
    bool flush(unsigned x,unsigned y,unsigned w,unsigned h,const std::uint16_t* pixels) override {
        if(!ready_||!pixels||!w||!h||x>=product.width||y>=product.height||w>product.width-x||h>product.height-y)return false;
#if defined(PLANESLATE_MICRO_480)
        if(x||y||w!=product.width||h!=product.height)return false;
        if(!micro_480_board::flush_frame(pixels))return fail("Micro 2.8C display transfer failed");
#elif defined(PLANESLATE_MICRO)
        for(unsigned row=0;row<h;){unsigned rows=std::min(12u,h-row);for(unsigned i=0;i<rows*w;++i){auto v=pixels[row*w+i];transfer_[i]=(v>>8)|(v<<8);}
            if(esp_lcd_panel_draw_bitmap(panel_,x,y+row,x+w,y+row+rows,transfer_)!=ESP_OK||xSemaphoreTake(done_,pdMS_TO_TICKS(1000))!=pdTRUE)return fail("Display transfer failed; restart required");row+=rows;}
#elif defined(PLANESLATE_PLUS)
        // Landscape logical framebuffer -> native portrait panel, clockwise.
        // Only complete frames are accepted; no ambiguous partial rotation.
        if(x||y||w!=1280||h!=720)return false;
        for(unsigned yy=0;yy<720;++yy)for(unsigned xx=0;xx<1280;++xx)portrait_[xx*720+(719-yy)]=pixels[yy*1280+xx];
        if(esp_lcd_panel_draw_bitmap(panel_,0,0,720,1280,portrait_)!=ESP_OK)return fail("Plus display transfer failed");
#elif defined(PLANESLATE_MINI)
        if(x||y||w!=product.width||h!=product.height)return false;
        auto* next=scanout_[next_scanout_];
        std::memcpy(next,pixels,w*h*sizeof(*pixels));
        if(esp_lcd_panel_draw_bitmap(panel_,0,0,w,h,next)!=ESP_OK)return fail("Mini display buffer swap failed");
        // Discard a queued completion, then allow any in-flight scanout to finish
        // before the old buffer can be reused by a later flush.
        xSemaphoreTake(frame_complete_,0);
        for(unsigned i=0;i<2;++i)if(xSemaphoreTake(frame_complete_,pdMS_TO_TICKS(100))!=pdTRUE)
            return fail("Mini display refresh timed out");
        next_scanout_^=1;
#else
        if(esp_lcd_panel_draw_bitmap(panel_,x,y,x+w,y+h,pixels)!=ESP_OK)return fail("Display transfer failed; restart required");
#endif
        return true;
    }
    void brightness(unsigned value) override {brightness_=std::min(100u,value);if(pwm_&&ready_&&!asleep_)ledcWrite(backlight,backlight_duty(brightness_));}
    void sleep(bool enabled) override {asleep_=enabled;if(pwm_&&ready_)ledcWrite(backlight,backlight_duty(enabled?0:brightness_));}
} panel;
class Touch final:public ports::Touch {
    std::uint8_t address_=0;
    ports::TouchSample last_{0,0,false,0};
    bool read_reg(unsigned reg,std::uint8_t* data,unsigned count){
#if defined(PLANESLATE_MICRO) && !defined(PLANESLATE_MICRO_480)
        auto& wire=Wire1;
#else
        auto& wire=Wire;
#endif
        wire.beginTransmission(address_);
#if !defined(PLANESLATE_MICRO) || defined(PLANESLATE_MICRO_480)
        wire.write(reg>>8);
#endif
        wire.write(reg&255);if(wire.endTransmission(false)!=0||wire.requestFrom(address_,static_cast<std::uint8_t>(count))!=count)return false;
        for(unsigned i=0;i<count;++i)data[i]=wire.read();return true;
    }
    bool write_reg(unsigned reg,std::uint8_t value){
#if defined(PLANESLATE_MICRO) && !defined(PLANESLATE_MICRO_480)
        auto& wire=Wire1;
#else
        auto& wire=Wire;
#endif
        wire.beginTransmission(address_);
#if !defined(PLANESLATE_MICRO) || defined(PLANESLATE_MICRO_480)
        wire.write(reg>>8);
#endif
        wire.write(reg&255);wire.write(value);return wire.endTransmission()==0;
    }
public:
    bool begin(){
#if defined(PLANESLATE_MICRO) && !defined(PLANESLATE_MICRO_480)
        if(!start_board_io()||!Wire1.begin(1,3,400000)||!expander_output(1,0))return false;delay(10);if(!expander_output(1,1))return false;delay(50);
        Wire1.setTimeOut(20);address_=0x15;std::uint8_t id;pinMode(4,INPUT_PULLUP);
        if(!read_reg(0xa7,&id,1)||!write_reg(0xfe,1)){address_=0;return false;}
#else
#if defined(PLANESLATE_MICRO_480)
        using namespace micro_480_board;
        if(!start_board_io())return false;
        pinMode(touch_interrupt,OUTPUT);
        digitalWrite(touch_interrupt,LOW); // Select the GT911's 0x5d address at reset.
        bool reset_ok=expander_output(touch_reset,0);
        if(reset_ok){delay(10);reset_ok=expander_output(touch_reset,touch_reset);delay(200);}
        pinMode(touch_interrupt,INPUT);
        if(!reset_ok)return false;
#else
        if(!Wire.begin(7,8,400000))return false;Wire.setTimeOut(20);
#endif
        // GT911/GT9271 share the same address and contact registers.
        for(auto addr:{0x5d,0x14}){address_=addr;std::uint8_t id[4];if(read_reg(0x8140,id,4))return true;}
        address_=0;return false;
#endif
        return true;
    }
    std::optional<ports::TouchSample> read() override {
        if(!address_)return {};
#if defined(PLANESLATE_MICRO) && !defined(PLANESLATE_MICRO_480)
        std::uint8_t b[6];if(!read_reg(1,b,6))return {};
        if((b[1]&15)>1)return ports::TouchSample{-1,-1,false,millis()};
        last_.pressed=(b[1]&15)==1;
        if(last_.pressed){last_.x=((b[2]&15)<<8)|b[3];last_.y=((b[4]&15)<<8)|b[5];}
#else
        mini_diag::add(mini_diag::Counter::polls);mini_diag::mark(mini_diag::Lane::touch,mini_diag::Phase::status);
        std::uint8_t status;if(!read_reg(0x814e,&status,1)){mini_diag::add(mini_diag::Counter::status_error);mini_diag::mark(mini_diag::Lane::touch,mini_diag::Phase::idle);return {};}
        mini_diag::i2c_ok();
        if(!(status&0x80))mini_diag::add(mini_diag::Counter::no_ready);
        if(status&0x80){unsigned count=status&15;std::uint8_t b[16]{};
            mini_diag::add(mini_diag::Counter::ready);mini_diag::frame();
            mini_diag::mark(mini_diag::Lane::touch,mini_diag::Phase::contacts);
            if(count>0&&count<=2&&!read_reg(0x814f,b,count*8)){mini_diag::add(mini_diag::Counter::data_error);mini_diag::mark(mini_diag::Lane::touch,mini_diag::Phase::idle);return {};}
            if(count>0&&count<=2)mini_diag::i2c_ok();
            mini_diag::mark(mini_diag::Lane::touch,mini_diag::Phase::acknowledge);
            if(!write_reg(0x814e,0)){mini_diag::add(mini_diag::Counter::ack_error);mini_diag::mark(mini_diag::Lane::touch,mini_diag::Phase::idle);return {};}
            mini_diag::i2c_ok();mini_diag::mark(mini_diag::Lane::touch,mini_diag::Phase::idle);
            mini_diag::add(count>0?mini_diag::Counter::pressed:mini_diag::Counter::released);
            if(count>2){mini_diag::add(mini_diag::Counter::invalid_contacts);last_.pressed=false;return ports::TouchSample{-1,-1,false,millis()};}
            last_.pressed=count>0;last_.contacts=count;
            if(last_.pressed){last_.id=b[0];last_.x=b[1]|(b[2]<<8);last_.y=b[3]|(b[4]<<8);}
            if(count==2){last_.id2=b[8];last_.x2=b[9]|(b[10]<<8);last_.y2=b[11]|(b[12]<<8);
                if(last_.id>last_.id2){std::swap(last_.id,last_.id2);std::swap(last_.x,last_.x2);std::swap(last_.y,last_.y2);}}
        }
#endif
        mini_diag::mark(mini_diag::Lane::touch,mini_diag::Phase::idle);
        last_.at=millis();
#if defined(PLANESLATE_PLUS)
        auto logical=last_;
        logical.x=last_.y;logical.y=719-last_.x;
        logical.x2=last_.y2;logical.y2=719-last_.x2;
        return logical;
#elif defined(PLANESLATE_MICRO_480)
        auto logical=last_;
        micro_480_board::orient_touch(logical.x,logical.y);
        if(logical.contacts==2)micro_480_board::orient_touch(logical.x2,logical.y2);
        return logical;
#else
        return last_;
#endif
    }
} touch;
}
bool start_board_io(){
#if defined(PLANESLATE_MICRO)
    if(io_ready)return true;
    if(!expander_mutex)expander_mutex=xSemaphoreCreateMutex();
    if(!expander_mutex)return false;
#if defined(PLANESLATE_MICRO_480)
    io_ready=Wire.begin(micro_480_board::i2c_sda,micro_480_board::i2c_scl,400000);
#else
    io_ready=Wire.begin(11,10,100000);
#endif
    Wire.setTimeOut(20);return io_ready;
#else
    return true;
#endif
}
bool expander_output(std::uint8_t mask,std::uint8_t high){
#if defined(PLANESLATE_MICRO)
    if(!io_ready||!expander_mutex)return false;xSemaphoreTake(expander_mutex,portMAX_DELAY);
    auto update=[](std::uint8_t reg,std::uint8_t set,std::uint8_t clear){Wire.beginTransmission(0x20);Wire.write(reg);
        if(Wire.endTransmission(false)!=0||Wire.requestFrom(std::uint8_t(0x20),std::uint8_t(1))!=1)return false;
        auto value=static_cast<std::uint8_t>((Wire.read()|set)&~clear);Wire.beginTransmission(0x20);Wire.write(reg);Wire.write(value);return Wire.endTransmission()==0;};
    bool ok=update(1,high&mask,mask&~high)&&update(3,0,mask);xSemaphoreGive(expander_mutex);return ok;
#else
    (void)mask;(void)high;return false;
#endif
}
ports::Display& board_display(){return panel;}
ports::Touch& board_touch(){return touch;}
bool start_board_touch(){bool ok=touch.begin();if(!ok)panel_status+="; touch unavailable";return ok;}
const std::string& display_status(){return panel_status;}
} // namespace planeslate::esp
#endif
