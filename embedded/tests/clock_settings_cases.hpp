#pragma once
void clock_settings_cases(){
    for(const auto product:{micro,mini,plus}){
        MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning provisioning(network);
        SetupApi api(store,settings,provisioning,product,"test-nonce");
        JsonDocument config;CHECK(!deserializeJson(config,configuration));
        CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200);
        CHECK(settings.clock_style=="split-flap");
        for(const char* style:{"split-flap","digital","analog"}){
            config["clock_style"]=style;
            CHECK(api.handle(request("/api/settings",encoded(config)),1000).status==200);
            const auto expected=product.width==1280&&std::string(style)=="analog"?"split-flap":style;
            CHECK(settings.clock_style==expected);
            Settings restored;CHECK(store.load(restored)==ReadStatus::ok&&restored.clock_style==expected);
            CHECK(restored.password=="test-password"&&restored.location_name=="Zurich, CH");
            auto status_request=request("/api/status");status_request.method="GET";
            JsonDocument status;CHECK(!deserializeJson(status,api.handle(status_request,1000).body));
            CHECK(status["clock_styles"].size()==(product.width==1280?2u:3u));
        }
        std::string saved;CHECK(encode_settings(settings,saved));JsonDocument old;CHECK(!deserializeJson(old,saved));
        Settings restored;
        for(const char* style:{"digital","analog","split-flap"}){old["clock_style"]=style;CHECK(decode_settings(encoded(old),restored)&&restored.clock_style==style);}
        old["clock_style"]="invalid";CHECK(decode_settings(encoded(old),restored)&&restored.clock_style=="split-flap");
        old["clock_style"]=42;CHECK(decode_settings(encoded(old),restored)&&restored.clock_style=="split-flap");
        old.remove("clock_style");CHECK(decode_settings(encoded(old),restored)&&restored.clock_style=="split-flap");
    }
}
