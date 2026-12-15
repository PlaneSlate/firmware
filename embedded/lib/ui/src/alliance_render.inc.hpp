namespace {
constexpr AllianceButton mini_back{152,111,108,44},plus_back{23,14,150,54};
constexpr AllianceButton mini_overview{180,220,211,51},mini_members{409,220,211,51};
constexpr AllianceButton mini_wiki_de{225,665,168,48},mini_wiki_en{407,665,168,48};
constexpr AllianceButton plus_wiki_de{42,625,243,53},plus_wiki_en{300,625,243,53};
constexpr int mini_member_top=292,mini_member_height=62,mini_member_count=5;
constexpr int plus_member_top=137,plus_member_height=61;
constexpr unsigned mini_description_rows=9,plus_description_rows=12;

void alliance_card(Canvas& c,AllianceButton button){
    c.rect(button.x,button.y,button.w,button.h,grid);
    c.rect(button.x+1,button.y+1,button.w-2,button.h-2,background);
}
void alliance_text_button(Canvas& c,AllianceButton button,const std::string& label,bool selected=false){
    alliance_card(c,button);
    if(selected)c.rect(button.x+2,button.y+button.h-4,button.w-4,2,accent);
    c.text(button.x+button.w/2,button.y+(button.h-24)/2,label,0,accent,button.w-12);
}
std::vector<std::string> alliance_lines(Canvas& c,const AirlineAlliance& group,bool mini,bool german){
    const auto& preferred=german?group.description_de:group.description_en;
    const auto& other=german?group.description_en:group.description_de;
    const auto& description=preferred.empty()?other:preferred;
    if(description.empty())return {};
    return wrapped(c,description,mini?1:0,mini?484:498);
}
unsigned alliance_scroll(unsigned current,std::size_t total,unsigned visible,Gesture gesture){
    const unsigned maximum=total>visible?unsigned(total-visible):0;
    if(gesture==Gesture::up)return std::min(maximum,current+1);
    if(gesture==Gesture::down)return current?current-1:0;
    return std::min(maximum,current);
}
void alliance_member_detail(PlusDetailState& state,const AllianceMember& member){
    auto origin=std::make_shared<PlusDetailState>(state);
    auto identity=std::make_shared<CatalogIdentity>();
    identity->airline_id=member.id;identity->airline_name=member.name;identity->airline_icao=member.icao;
    if(state.aircraft.catalog)identity->version=state.aircraft.catalog->version;
    state={};state.kind=DetailKind::airline;state.aircraft.catalog=std::move(identity);
    state.aircraft.airline_icao=member.icao;state.alliance_parent=std::move(origin);
}
void render_alliance_members(Canvas& c,const View& v,const PlusDetailState& state,bool mini){
    const auto& group=*state.alliance;
    const unsigned rows=mini?mini_member_count:alliance_logo_page_size;
    const auto offset=alliance_scroll(state.alliance_offset,group.members.size(),rows,Gesture::tap);
    const auto last=std::min<unsigned>(offset+rows,unsigned(group.members.size()));
    for(unsigned i=offset;i<last;++i){
        const int y=mini?mini_member_top+int(i-offset)*mini_member_height:plus_member_top+int(i-offset)*plus_member_height;
        const auto& member=group.members[i];
        const AllianceButton row=mini?AllianceButton{148,y,504,56}:AllianceButton{591,y,661,55};
        alliance_card(c,row);
        int left=row.x+16;
        if(!mini&&v.live.alliance_logo_group==group.id&&v.live.alliance_logo_offset==offset){
            const auto& logo=v.live.alliance_member_logos[i-offset];
            if(logo){plus_fit_image(c,logo,{left,y+9,110,35});left+=126;}
        }
        c.text(left,y+16,member.name,0,white,row.x+row.w-left-112,false);
        c.text(row.x+row.w-91,y+16,member.icao,0,muted,62,false);
        c.text(row.x+row.w-25,y+16,">",0,accent,16,false);
    }
    if(group.members.empty())return;
    std::string count=std::to_string(offset+1)+"–"+std::to_string(last)+" / "+std::to_string(group.members.size());
    if(group.members.size()>rows)count+=c.german?" · Wischen":" · Swipe";
    c.text(mini?400:920,mini?617:643,count,0,muted,410);
}
}
void draw_alliance_badge(Canvas& c,AllianceButton button,const AirlineAlliance& group){
    alliance_card(c,button);
    const int x=button.x+10;
    if(group.logo)plus_fit_image(c,group.logo,{x,button.y+7,48,button.h-14});
    else {
        const int cx=x+13,cy=button.y+button.h/2,r=8;
        c.line(cx-r,cy,cx,cy-r,accent);c.line(cx,cy-r,cx+r,cy,accent);
        c.line(cx+r,cy,cx,cy+r,accent);c.line(cx,cy+r,cx-r,cy,accent);
    }
    const int start=x+(group.logo?57:30);
    c.text(start,button.y+(button.h-24)/2,group.name,0,accent,button.x+button.w-start-25,false);
    c.text(button.x+button.w-22,button.y+(button.h-24)/2,">",0,accent,16,false);
}
bool alliance_detail_touch(PlusDetailState& state,const Settings& settings,Gesture gesture,int x,int y,bool mini){
    const auto group=state.alliance;
    if(!group){state.back();return true;}
    const bool tap=gesture==Gesture::tap;
    if(gesture==Gesture::right||(tap&&(mini?mini_back:plus_back).contains(x,y))){state.back();return true;}
    if(!state.alliance_url.empty())return true;
    if(tap&&mini){
        if(mini_overview.contains(x,y)){state.alliance_members=false;return true;}
        if(mini_members.contains(x,y)){state.alliance_members=true;return true;}
    }
    if(tap&&(!mini||!state.alliance_members)){
        if((mini?mini_wiki_de:plus_wiki_de).contains(x,y)&&valid_article_url(group->wikipedia_de)){
            state.alliance_url=group->wikipedia_de;return true;
        }
        if((mini?mini_wiki_en:plus_wiki_en).contains(x,y)&&valid_article_url(group->wikipedia_en)){
            state.alliance_url=group->wikipedia_en;return true;
        }
    }
    const bool in_members=mini?state.alliance_members:x>=585;
    if(gesture==Gesture::up||gesture==Gesture::down){
        if(in_members)state.alliance_offset=alliance_scroll(state.alliance_offset,group->members.size(),
            mini?mini_member_count:alliance_logo_page_size,gesture);
        else{
            Canvas measure(nullptr,mini?800:1280,mini?800:720);
            state.alliance_text_offset=alliance_scroll(state.alliance_text_offset,
                alliance_lines(measure,*group,mini,settings.language=="de").size(),
                mini?mini_description_rows:plus_description_rows,gesture);
        }
        return true;
    }
    if(tap&&in_members){
        const int first_y=mini?mini_member_top:plus_member_top;
        const int row_height=mini?mini_member_height:plus_member_height;
        const int left=mini?148:591,right=mini?652:1252;
        const unsigned rows=mini?mini_member_count:alliance_logo_page_size;
        if(x>=left&&x<right&&y>=first_y&&y<first_y+int(rows)*row_height&&(y-first_y)%row_height<55){
            const auto index=std::size_t(state.alliance_offset)+unsigned((y-first_y)/row_height);
            if(index<group->members.size())alliance_member_detail(state,group->members[index]);
        }
    }
    return true;
}
void render_alliance_detail(Canvas& c,const View& v,const PlusDetailState& state){
    c.clear(background);c.german=v.settings.language=="de";
    if(!state.alliance)return;
    const auto& group=*state.alliance;
    const bool mini=c.round;
    alliance_text_button(c,mini?mini_back:plus_back,c.german?"Zurück":"Back");
    const std::string heading=c.german?"Airline-Allianz":"Airline Alliance";
    c.text(mini?400:640,mini?56:24,heading,1,muted,390);
    if(!state.alliance_url.empty()){
        c.text(mini?400:640,mini?173:107,group.name,2,white,490);
        render_detail_qr(c,state.alliance_url,mini?225:420,mini?231:156,mini?350:440);
        c.text(mini?400:640,mini?606:620,c.german?"Mit der Kamera scannen":"Scan with your phone camera",0,muted,450);
        return;
    }
    if(group.logo)plus_fit_image(c,group.logo,mini?PlusBox{334,97,132,62}:PlusBox{42,101,218,98});
    const int title_x=mini?400:42,title_y=mini?162:215;
    c.text(title_x,title_y,group.name,2,white,mini?440:502,mini);
    const auto count=std::to_string(group.members.size())+(c.german?" Mitglieder im PlaneSlate-Katalog":" members in the PlaneSlate catalog");
    if(mini){
        alliance_text_button(c,mini_overview,c.german?"Übersicht":"Overview",!state.alliance_members);
        alliance_text_button(c,mini_members,c.german?"Mitglieder":"Members",state.alliance_members);
    }else{
        c.line(565,100,565,678,grid);
        c.text(590,98,count,1,accent,660,false);
    }
    if(!mini||!state.alliance_members){
        if(mini)c.text(400,292,count,0,muted,490);
        const auto lines=alliance_lines(c,group,mini,c.german);
        const auto rows=mini?mini_description_rows:plus_description_rows;
        const auto start=alliance_scroll(state.alliance_text_offset,lines.size(),rows,Gesture::tap);
        const int row_height=mini?33:25;
        for(unsigned i=start;i<lines.size()&&i<start+rows;++i)
            c.text(mini?158:42,(mini?335:276)+int(i-start)*row_height,lines[i],mini?1:0,white,mini?484:498,false);
        if(lines.size()>rows)c.text(mini?400:290,mini?630:584,c.german?"Zum Weiterlesen wischen":"Swipe to read more",0,muted,420);
        if(valid_article_url(group.wikipedia_de))alliance_text_button(c,mini?mini_wiki_de:plus_wiki_de,"Wikipedia DE");
        if(valid_article_url(group.wikipedia_en))alliance_text_button(c,mini?mini_wiki_en:plus_wiki_en,"Wikipedia EN");
    }
    if(!mini||state.alliance_members)render_alliance_members(c,v,state,mini);
}
