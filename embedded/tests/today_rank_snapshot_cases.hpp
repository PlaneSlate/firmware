#pragma once
void today_rank_snapshot_cases(){
    TodayRanks original={{"BBB","Long original airline name",{},7},{"AAA","Another original airline",{},3}};
    auto copy=original;const TodayRanks& a=original;const TodayRanks& b=copy;
    CHECK(a.size()==2&&b.size()==2&&&a[0]==&b[0]); // Publishing/copying does not duplicate names.
    copy[0].name="Changed on worker";copy[0].count=9;
    CHECK(a[0].name=="Long original airline name"&&a[0].count==7);CHECK(b[0].name=="Changed on worker"&&&a[0]!=&b[0]);
    auto sorted=original;std::sort(sorted.begin(),sorted.end(),[](const auto& x,const auto& y){return x.code<y.code;});
    CHECK(static_cast<const TodayRanks&>(sorted).front().code=="AAA"&&a.front().code=="BBB");
    auto erased=original;const TodayRanks& stable=erased;auto where=stable.cbegin()+1;erased.erase(where);
    CHECK(erased.size()==1&&a.size()==2&&a.back().code=="AAA");
    auto cleared=original;cleared.clear();CHECK(cleared.empty()&&a.size()==2);
    auto appended=original;appended.push_back({"CCC","Third airline",{},2});CHECK(appended.size()==3&&a.size()==2);
    TodayRanks empty;const auto& ce=empty;CHECK(ce.begin()==ce.end());empty.reserve(8);CHECK(empty.empty());
    TodaySummary first;first.airlines=original;auto published=first;first.airlines[0].count=99;
    CHECK(static_cast<const TodaySummary&>(published).airlines[0].count==7&&static_cast<const TodaySummary&>(first).airlines[0].count==99);
    TodaySummary moved=std::move(first);CHECK(static_cast<const TodaySummary&>(moved).airlines[0].count==99);
}
