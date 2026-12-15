#pragma once
#include "planeslate/domain.hpp"
#include <cstdint>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <functional>
namespace planeslate {
class PlaceIndex;
// Streams the existing flash-resident gzip catalogs with bounded working memory.
class PlaceSearch {
public:
    struct Asset {
        const std::uint8_t* first=nullptr;std::size_t second=0;
        std::function<int(std::uint8_t*,std::size_t)> read;
        Asset()=default;
        Asset(const std::uint8_t* data,std::size_t size):first(data),second(size){}
        Asset(std::size_t size,std::function<int(std::uint8_t*,std::size_t)> reader):first(nullptr),second(size),read(std::move(reader)){}
    };
    PlaceSearch();
    ~PlaceSearch();
    bool begin(const std::string&,const std::vector<Asset>&);
    bool step(std::size_t output_budget=8192);
    bool failed() const;
    std::string result() const;
    std::optional<Position> airport_position(const std::string& code) const;
    void cancel();
    void use_index(const PlaceIndex* index){index_=index;}
private:
    struct State;
    std::unique_ptr<State> state_;
    const PlaceIndex* index_=nullptr,*cache_index_=nullptr;
    std::string cache_query_;
    std::vector<unsigned> cache_rows_;
    bool cache_complete_=false;
    void remember();
};
}
