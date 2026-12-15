#pragma once
#include "planeslate/place_search.hpp"
#include "planeslate/domain.hpp"
#include <functional>
#include <string_view>
namespace planeslate {
// Prepared immutable index and source rows; storage supplied by the platform.
class PlaceIndex {
public:
    using Allocate=std::function<void*(std::size_t)>;
    using Release=std::function<void(void*)>;
    PlaceIndex();~PlaceIndex();
    bool prepare(PlaceSearch::Asset,const std::vector<PlaceSearch::Asset>&,Allocate,Release);
    bool warm_step(std::size_t budget=65536);
    bool ready()const;bool failed()const;bool warming()const;
    std::size_t bytes()const;unsigned count()const;
    std::string_view key(unsigned)const;std::string_view row(unsigned)const;
    bool code(unsigned)const;bool same_row(unsigned,unsigned)const;
    unsigned lower_bound(const std::string&)const;
    std::optional<Position> airport_position(const std::string&)const;
private:
    struct State;std::unique_ptr<State> state_;
};
}
