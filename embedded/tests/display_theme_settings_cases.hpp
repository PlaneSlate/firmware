#pragma once
void display_theme_settings_cases(){
    for(const auto product:{micro,mini,plus}){
        MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning provisioning(network);
        SetupApi api(store,settings,provisioning,product,"test-nonce");
        JsonDocument config;CHECK(!deserializeJson(config,configuration));
        CHECK(settings.display_theme=="dark");
        CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200);
        for(const char* theme:{"light","dark","light"}){
            JsonDocument change;CHECK(!deserializeJson(change,configuration));change["display_theme"]=theme;
            CHECK(api.handle(request("/api/settings",encoded(change)),1000).status==200);
            CHECK(settings.display_theme==theme);
            Settings restored;CHECK(store.load(restored)==ReadStatus::ok&&restored.display_theme==theme);
            CHECK(restored.password=="test-password"&&restored.location_name=="Zurich, CH");
            auto get=request("/api/status");get.method="GET";JsonDocument status;
            CHECK(!deserializeJson(status,api.handle(get,1000).body));CHECK(status["display_theme"]==theme);
        }
        for(const char* invalid:{"auto","LIGHT","","blue"}){JsonDocument change;change["display_theme"]=invalid;CHECK(api.handle(request("/api/settings",encoded(change)),1000).status==400);CHECK(settings.display_theme=="light");}
        for(const char* raw:{"42","null","true","[]","{}"}){CHECK(api.handle(request("/api/settings",std::string("{\"display_theme\":")+raw+"}"),1000).status==400);CHECK(settings.display_theme=="light");}
        JsonDocument other;CHECK(!deserializeJson(other,configuration));other["brightness"]=70;CHECK(api.handle(request("/api/settings",encoded(other)),1000).status==200);CHECK(settings.display_theme=="light");
        std::string saved;CHECK(encode_settings(settings,saved));JsonDocument old;CHECK(!deserializeJson(old,saved));Settings restored;
        old.remove("display_theme");restored.display_theme="light";CHECK(decode_settings(encoded(old),restored)&&restored.display_theme=="dark");
        old["display_theme"]="unknown";CHECK(decode_settings(encoded(old),restored)&&restored.display_theme=="dark");
        old["display_theme"]=42;CHECK(decode_settings(encoded(old),restored)&&restored.display_theme=="dark");
        settings.display_theme="invalid";CHECK(!encode_settings(settings,saved));
    }
}
