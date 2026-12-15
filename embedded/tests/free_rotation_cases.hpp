#include "planeslate/rotation_raster.hpp"
static void free_rotation_checks(const std::string& out){
    CHECK(valid_screen_rotation(0)&&valid_screen_rotation(359.9)&&valid_screen_rotation(0.1));
    for(double bad:{-0.1,359.99999,360.0,45.01,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})CHECK(!valid_screen_rotation(bad));
    CHECK(quarter_rotation(90)&&!quarter_rotation(90.1));
    for(unsigned size:{360u,466u,800u}){
        // Use an off-centre mark as an independent clockwise-direction check.
        std::vector<std::uint16_t> pixels(size*size,ui::background),scratch(size*size);
        ui::Canvas c(pixels.data(),size);c.clear(ui::background);
        c.text(int(size*.15),int(size*.2),"PlaneSlate",2,ui::white,int(size*.7));
        c.line(size/4,size/2,3*size/4,size/2,ui::accent);
        c.line(size/2,size/4,size/2,3*size/4,ui::accent);
        const auto original=pixels;
        for(unsigned angle:{0u,90u,180u,270u}){
            pixels=original;CHECK(c.rotate(angle));
            std::vector<std::uint8_t> frame(ui::display_frame_bytes(size));
            CHECK(ui::encode_display_frame(frame.data(),frame.size(),pixels.data(),size,7,1234,angle));
            for(std::size_t i=0;i<original.size();++i)if(frame[16+2*i]!=(original[i]&255)||frame[17+2*i]!=(original[i]>>8))CHECK(false);
            CHECK(true);
        }
        pixels=original;CHECK(!c.rotate(0.5));CHECK(pixels==original);
        CHECK(c.rotate(0.5,scratch.data()));CHECK(pixels!=original);
        std::ofstream f(out+"/rotation-"+std::to_string(size)+"-0.5.ppm",std::ios::binary);f<<"P6\n"<<size<<' '<<size<<"\n255\n";
        for(auto p:pixels){const char rgb[]={char(((p>>11)&31)*255/31),char(((p>>5)&63)*255/63),char((p&31)*255/31)};f.write(rgb,3);}
        for(double angle:{0.1,0.5,1.0,44.5,90.0,90.1,179.9,180.0,270.0,359.9}){
            for(int y=int(size)/4;y<int(size)*3/4;y+=int(size)/10)for(int x=int(size)/4;x<int(size)*3/4;x+=int(size)/10){
                const auto radians=angle*3.141592653589793/180,centre=(size-1)/2.0;
                const int rx=std::lround(centre+std::cos(radians)*(x-centre)-std::sin(radians)*(y-centre));
                const int ry=std::lround(centre+std::sin(radians)*(x-centre)+std::cos(radians)*(y-centre));
                auto t=ui::orient_touch(ports::TouchSample{rx,ry,true,99},size,angle);
                CHECK(t&&std::abs(t->x-x)<=1&&std::abs(t->y-y)<=1&&t->at==99);
                t->pressed=false; // Release uses the same inverse geometry.
                auto release=ui::orient_touch(ports::TouchSample{rx,ry,false,100},size,angle);CHECK(release&&release->x==t->x&&release->y==t->y&&!release->pressed);
            }
        }
        std::vector<std::uint16_t> guards(size*size+2,0xa55a);pixels=original;CHECK(c.rotate(45,guards.data()+1));CHECK(guards.front()==0xa55a&&guards.back()==0xa55a);
    }
    ports::TouchSample pair{400,300,true,123};pair.contacts=2;pair.x2=450;pair.y2=350;
    auto t=ui::orient_touch(pair,800,0.5);CHECK(t&&t->contacts==2&&t->id==pair.id&&t->at==123);
    auto invalid=ui::orient_touch(ports::TouchSample{0,0,true,123},800,45);CHECK(invalid&&!invalid->pressed&&invalid->contacts==0&&invalid->x==-1);
}
