#include "planeslate/images.hpp"
#define PNG_MAX_BUFFERED_PIXELS 16386
#include <PNGdec.h>
#include <picosha2.h>
#include <algorithm>
#include <cstring>
#include <new>
namespace planeslate {
std::shared_ptr<const Image> decode_livery(Files& files,LiveryLibrary& library,const Aircraft& aircraft,Layout layout,
    LiveryResult& asset,unsigned maxw,unsigned maxh,const std::function<bool()>& current,LiveryArtwork artwork){
    std::array<std::string,5> attempted{};unsigned count=0;
    auto decode=[&](LiveryResult candidate){
        if((artwork==LiveryArtwork::exact_only&&candidate.status!=LiveryStatus::exact)||
           (current&&!current())||candidate.hash.empty()||std::find(attempted.begin(),attempted.begin()+count,candidate.hash)!=attempted.begin()+count)return std::shared_ptr<const Image>{};
        if(count<attempted.size())attempted[count++]=candidate.hash;
        auto image=decode_png(files,candidate,maxw,maxh,current);if(!image)return image;
        bool visible=false;for(unsigned i=0;i<image->width*image->height&&!visible;++i)visible=(image->pixels[i]&255)>0;
        if(!visible)return std::shared_ptr<const Image>{};
        asset=std::move(candidate);return image;
    };
    if(auto image=decode(asset))return image;
    if(current&&!current())return {};
    // A broken private PNG must still allow a public registration-specific
    // image, then the ordinary airline/master fallback. Never retry private.
    if(asset.version=="private")if(auto image=decode(library.aircraft(aircraft,layout,false)))return image;
    if(current&&!current())return {};
    auto normal=aircraft;
    if(aircraft.catalog){auto identity=detail::make_psram_shared<CatalogIdentity>(*aircraft.catalog);identity->livery_filename.clear();normal.catalog=std::move(identity);}
    if(auto image=decode(library.aircraft(normal,layout,false)))return image;
    if(current&&!current())return {};
    if(!aircraft.airline_icao.empty())if(auto image=decode(library.lookup(aircraft.type_icao,aircraft.airline_icao,layout)))return image;
    if(artwork==LiveryArtwork::exact_only||(current&&!current()))return {};
    return decode(library.lookup(aircraft.type_icao,{},layout));
}
std::shared_ptr<Image> allocate_image(unsigned w,unsigned h,bool landscape){
    if(!w||!h||w>(landscape?1280u:800u)||h>800||w*h>(landscape?1280u*720u:640000u))return {};
    std::unique_ptr<Image> image(new(std::nothrow) Image);
    if(!image)return {};
    image->pixels.reset(new(std::nothrow) std::uint32_t[w*h]{});
    if(!image->pixels)return {};
    image->width=w;image->height=h;return std::shared_ptr<Image>(image.release());
}
namespace {
unsigned be32(const std::uint8_t* p){return (unsigned(p[0])<<24)|(unsigned(p[1])<<16)|(unsigned(p[2])<<8)|p[3];}
struct Draw {
    Image& image;unsigned source_height,next=0,rows=0;
    const std::function<bool()>& current;
    std::array<std::uint32_t,256> palette{}; unsigned colors=0;
};
int row(PNGDRAW* line){
    auto& draw=*static_cast<Draw*>(line->pUser);
    if(draw.current&&!draw.current())return 0;
    if(line->y!=static_cast<int>(draw.rows)||(line->iPixelType!=3&&(line->iBpp!=8||(line->iPixelType!=2&&line->iPixelType!=6))))return 0;
    ++draw.rows;
    while(draw.next<draw.image.height&&draw.next*draw.source_height/draw.image.height==static_cast<unsigned>(line->y)){
        for(unsigned x=0;x<draw.image.width;++x){
            if(line->iPixelType==3){
                unsigned bit=(x*line->iWidth/draw.image.width)*line->iBpp;
                unsigned index=(line->pPixels[bit/8]>>(8-line->iBpp-bit%8))&((1u<<line->iBpp)-1);
                if(index>=draw.colors)return 0;
                draw.image.pixels[draw.next*draw.image.width+x]=draw.palette[index];continue;
            }
            auto p=line->pPixels+(x*line->iWidth/draw.image.width)*(line->iPixelType==6?4:3);
            draw.image.pixels[draw.next*draw.image.width+x]=(unsigned(p[0])<<24)|(unsigned(p[1])<<16)|(unsigned(p[2])<<8)|(line->iPixelType==6?p[3]:255);
        }
        ++draw.next;
    }
    return 1;
}
std::shared_ptr<const Image> decode_png_buffer(std::uint8_t* data,const LiveryResult& asset,
    unsigned maxw,unsigned maxh,const std::function<bool()>& current,bool allow_palette){
    const std::uint8_t signature[]={137,80,78,71,13,10,26,10};
    if(std::memcmp(data,signature,8))return {};
    // Liveries stay canonical RGB/RGBA8. Network map tiles may additionally use
    // non-interlaced indexed PNG, with bounded, CRC-checked palette and alpha.
    unsigned offset=8,write=8,colors=0;bool header=false,idat=false,ended=false,indexed=false,transparency=false;
    std::array<std::uint32_t,256> palette{};
    while(offset+12<=asset.bytes){
        unsigned n=be32(data+offset);if(n>asset.bytes-offset-12)return {};
        auto* type=data+offset+4;auto* payload=type+4;
        if(crc32(0,type,n+4)!=be32(payload+n))return {};
        bool keep=false;
        if(!std::memcmp(type,"IHDR",4)){
            if(header||offset!=8||n!=13||be32(payload)!=asset.width||be32(payload+4)!=asset.height||!((payload[8]==8&&(payload[9]==2||payload[9]==6))||
               (allow_palette&&payload[9]==3&&(payload[8]==1||payload[8]==2||payload[8]==4||payload[8]==8)))||payload[10]||payload[11]||payload[12])return {};
            header=true;keep=true;indexed=payload[9]==3;
        }else if(!std::memcmp(type,"PLTE",4)){
            if(!indexed||idat||colors||!n||n%3||n>768)return {};
            colors=n/3;for(unsigned i=0;i<colors;++i)palette[i]=(unsigned(payload[i*3])<<24)|(unsigned(payload[i*3+1])<<16)|(unsigned(payload[i*3+2])<<8)|255;
            keep=true;
        }else if(!std::memcmp(type,"tRNS",4)){
            if(!indexed||!colors||idat||transparency||n>colors)return {};
            transparency=true;for(unsigned i=0;i<n;++i)palette[i]=(palette[i]&0xffffff00)|payload[i];keep=true;
        }else if(!std::memcmp(type,"IDAT",4)){if(!header||ended||(indexed&&!colors))return {};idat=true;keep=true;}
        else if(!std::memcmp(type,"IEND",4)){if(!idat||n||offset+12!=asset.bytes)return {};ended=true;keep=true;}
        else if(!(type[0]&32)||!std::memcmp(type,"tRNS",4))return {};
        if(keep){std::memmove(data+write,data+offset,n+12);write+=n+12;}
        offset+=n+12;
    }
    if(offset!=asset.bytes||!ended)return {};
    unsigned w=asset.width,h=asset.height;
    if(w>maxw){h=std::max(1u,h*maxw/w);w=maxw;}
    if(h>maxh){w=std::max(1u,w*maxh/h);h=maxh;}
    auto image=allocate_image(w,h,maxw>800);if(!image)return {};
    std::unique_ptr<PNG> png(new(std::nothrow) PNG);if(!png)return {};
    if(png->openRAM(data,write,row)!=PNG_SUCCESS)return {};
    Draw draw{*image,asset.height,0,0,current,palette,colors};
    auto result=png->decode(&draw,PNG_CHECK_CRC);
    if(result!=PNG_SUCCESS||draw.rows!=asset.height||draw.next!=h)return {};
    return image;
}
}
std::shared_ptr<const Image> decode_png(Files& files,const LiveryResult& asset,unsigned maxw,unsigned maxh,const std::function<bool()>& current,bool allow_palette){
    if((asset.status!=LiveryStatus::exact&&asset.status!=LiveryStatus::silhouette)||!safe_relative_path(asset.path)||
       asset.bytes<57||asset.bytes>4*1024*1024||!asset.width||!asset.height||asset.width>2048||asset.height>2048||
       !maxw||!maxh||maxw>1280||maxh>800||maxw*maxh>1280*720)return {};
    if(current&&!current())return {};
    auto reader=files.open(asset.path);if(!reader)return {};
    // Decode the same bounded snapshot that was checked against the manifest.
    std::unique_ptr<std::uint8_t[]> data(new(std::nothrow) std::uint8_t[asset.bytes]);if(!data)return {};
    picosha2::hash256_one_by_one hash;unsigned done=0;
    while(done<asset.bytes){
        if(current&&!current())return {};
        auto n=reader->read(reinterpret_cast<char*>(data.get()+done),std::min(4096u,asset.bytes-done));
        if(n<=0||static_cast<unsigned>(n)>asset.bytes-done)return {};
        hash.process(data.get()+done,data.get()+done+n);done+=n;
    }
    char extra;if(reader->read(&extra,1)!=0)return {};reader.reset();hash.finish();
    if(picosha2::get_hash_hex_string(hash)!=asset.hash)return {};
    return decode_png_buffer(data.get(),asset,maxw,maxh,current,allow_palette);
}
std::shared_ptr<const Image> decode_network_tile(std::string bytes,unsigned size){
    if(bytes.size()<57||bytes.size()>512*1024||(size!=256&&size!=512))return {};
    LiveryResult metadata;
    metadata.bytes=bytes.size();
    metadata.width=metadata.height=size;
    return decode_png_buffer(reinterpret_cast<std::uint8_t*>(bytes.data()),metadata,size,size,{},true);
}
std::shared_ptr<const Image> decode_catalog_logo(std::string_view base64){
    constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if(base64.size()>120000||base64.size()<76||base64.size()%4)return {};
    std::unique_ptr<std::uint8_t[]> raw(new(std::nothrow) std::uint8_t[base64.size()/4*3]);
    if(!raw)return {};
    unsigned size=0;
    for(std::size_t i=0;i<base64.size();i+=4){
        unsigned bits=0,padding=0;
        for(unsigned j=0;j<4;++j){
            const char c=base64[i+j];
            if(c=='='&&i+4==base64.size()&&j>=2){++padding;bits<<=6;continue;}
            const auto value=alphabet.find(c);
            if(padding||value==alphabet.npos)return {};
            bits=(bits<<6)|unsigned(value);
        }
        for(unsigned j=0;j<3-padding;++j)raw[size++]=std::uint8_t(bits>>(16-8*j));
    }
    if(size<57)return {};
    LiveryResult asset;asset.bytes=size;asset.width=be32(raw.get()+16);asset.height=be32(raw.get()+20);
    if(!asset.width||!asset.height||asset.width>128||asset.height>96)return {};
    return decode_png_buffer(raw.get(),asset,128,96,{},false);
}
}
