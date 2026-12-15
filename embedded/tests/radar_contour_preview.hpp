// Preview through the complete production Radar renderer, at actual marker size.
void radar_contour_preview(const std::string& input,const std::string& output){
    std::ifstream f(input);std::string raw((std::istreambuf_iterator<char>(f)),{});CHECK(raw.size()<65536);
    JsonDocument doc;CHECK(!deserializeJson(doc,raw));CHECK(doc.size()==6);
    auto crop=[&](const std::string& name,const ui::Canvas& c,int x,int y,int side){
        std::ofstream file(output+"/"+name+".ppm",std::ios::binary);file<<"P6\n"<<side<<' '<<side<<"\n255\n";
        for(int yy=y-side/2;yy<y+side/2;++yy)for(int xx=x-side/2;xx<x+side/2;++xx){
            auto p=c.pixels[yy*c.size+xx];unsigned char rgb[3]={static_cast<unsigned char>(((p>>11)&31)*255/31),static_cast<unsigned char>(((p>>5)&63)*255/63),static_cast<unsigned char>((p&31)*255/31)};file.write(reinterpret_cast<char*>(rgb),3);
        }
    };
    for(unsigned size:{360u,800u})for(const auto style:{"dark-matter","positron"}){
        std::vector<std::uint16_t> pixels(size*size+2,0xabcd);ui::Canvas c(pixels.data()+1,size);
        Settings settings;settings.radius=Radius::normal;settings.map_style=style;settings.show_airports=false;settings.show_aircraft_trails=false;
        settings.interest.look_outside=false;settings.interest.special_highlights=false;
        Navigation nav;nav.page=1;LiveSnapshot live;
        auto map=std::make_shared<MapFrame>();auto image=allocate_image(size,size);
        const bool dark=std::string(style)=="dark-matter";
        std::fill(image->pixels.get(),image->pixels.get()+size*size,dark?0x0e2427ffu:0xd9dfe0ffu);
        map->image=image;map->fallback=false;map->loaded=map->expected=1;live.radar_map=map;
        live.traffic.last_success=10000;ui::View view{settings,nav,live,10000,false,{}};view.setup_connected=true;
        for(JsonPair entry:doc.as<JsonObject>()){
            auto profile=std::make_shared<CatalogIdentity>();profile->radar_symbol="airliner_standard";
            Aircraft a;a.icao24="abc123";a.callsign=entry.key().c_str();a.type_icao=a.callsign;a.catalog=profile;
            const int x=size/2+std::lround(.46*(size/2)),y=size/2;
            for(int heading:{0,45,90})for(bool proposed:{false,true}){
                profile->radar_points.clear();if(proposed)for(auto p:entry.value().as<JsonArray>())profile->radar_points.emplace_back(p[0].as<int>(),p[1].as<int>());
                CHECK(!proposed||(profile->radar_points.size()>=3&&profile->radar_points.size()<=32));
                a.heading_degrees=heading;live.radar_population={{a,25*.46,90}};live.traffic.population=live.radar_population;
                ui::render(c,view);CHECK(pixels.front()==0xabcd&&pixels.back()==0xabcd);
                const auto name=std::to_string(size)+"-"+a.type_icao+"-"+style+"-"+std::to_string(heading)+(proposed?"-after":"-before");
                crop(name,c,x,y,size==360?48:68);
                if(proposed&&heading==0&&a.type_icao=="A319")save(output+"/"+std::to_string(size)+"-radar-contour-context-"+style+".ppm",c);
            }
        }
    }
    std::cout<<checks<<" native contour preview checks passed\n";
}
