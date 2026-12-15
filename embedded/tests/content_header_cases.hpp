#pragma once
void content_header_cases(const std::string& output){
    for(const std::string device:{"micro_360","mini_800","plus_1280"})for(unsigned variant=0;variant<11;++variant){
        JsonDocument header;header["format"]="planeslate-content-v1";header["product"]=device=="plus_1280"?"mini_800":device;
        header["version"]="1.0.32";header["sequence"]=17;header["requires"]["content_reader"]=1;
        for(unsigned i=0;i<2;++i){auto part=header["components"].add<JsonObject>();part["kind"]=i?"catalog":"library";part["bytes"]=1;part["sha256"]=std::string(64,'0');}
        if(variant==1)header["airport_variant"]=nullptr;
        if(variant==2)header["airport_variant"]="";
        if(variant==3)header["airport_variant"]="mini";
        if(variant==4)header["airport_variant"]="plus";
        if(variant==5)header["airport_variant"]="micro";
        if(variant==6)header["airport_variant"]="unsupported";
        if(variant==7)header["airport_variant"]=7;
        if(variant==8)header["airport_variant"]=false;
        if(variant==9)header["airport_variant"].to<JsonArray>();
        if(variant==10)header["airport_variant"].to<JsonObject>();
        std::string wire;serializeJson(header,wire);wire+='\n';
        const bool expected=variant<3||(variant==3&&device=="mini_800")||(variant==4&&device=="plus_1280");
        ContentUpdate update(output+"/content-header-cases",device,wire.size()+2,std::string(64,'0'));
        const bool accepted=update.write(wire.data(),wire.size(),1);
        if(accepted!=expected)std::cerr<<"Content header device="<<device<<" variant="<<variant<<" error="<<update.error()<<"\n";
        CHECK(accepted==expected);
        CHECK(!update.finish(2)); // A header alone must never activate content.
    }
}
