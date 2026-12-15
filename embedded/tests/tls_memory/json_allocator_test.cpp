#include "planeslate/json_helpers.hpp"
#include <cassert>
#include <limits>
#include <iostream>
static unsigned calls=0;
static bool fail=false;
void* heap_caps_malloc(std::size_t n,unsigned caps){assert(caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));++calls;return fail?nullptr:std::malloc(n);}
void* heap_caps_realloc(void* p,std::size_t n,unsigned caps){assert(caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));++calls;return fail?nullptr:std::realloc(p,n);}
int main(){
    planeslate::detail::BudgetAllocator allocator(256,true);
    auto* p=static_cast<char*>(allocator.allocate(64));assert(p&&calls==1);p[0]='a';
    fail=true;assert(!allocator.reallocate(p,128)&&calls==2);assert(p[0]=='a');
    assert(!allocator.allocate(32)&&calls==3); // No fallback into internal malloc.
    fail=false;p=static_cast<char*>(allocator.reallocate(p,128));assert(p&&p[0]=='a'&&calls==4);
    assert(!allocator.allocate(129)&&calls==4);allocator.deallocate(p);
    p=static_cast<char*>(allocator.allocate(256));assert(p&&calls==5);allocator.deallocate(p);
    planeslate::detail::BudgetAllocator normal(64,false);p=static_cast<char*>(normal.allocate(64));assert(p&&calls==5);normal.deallocate(p);
    planeslate::detail::BudgetAllocator huge(std::numeric_limits<std::size_t>::max(),true);
    assert(!huge.allocate(std::numeric_limits<std::size_t>::max())&&calls==5);
    {
        planeslate::detail::BudgetAllocator shrink_budget(128,true);
        auto* original=static_cast<char*>(shrink_budget.allocate(128));assert(original);original[0]='s';
        fail=true;assert(shrink_budget.reallocate(original,64)==original&&original[0]=='s');
        fail=false;const auto before=calls;
        assert(!shrink_budget.allocate(1)&&calls==before); // Retained capacity still consumes the full budget.
        shrink_budget.deallocate(original);
        auto* replacement=shrink_budget.allocate(128);assert(replacement);shrink_budget.deallocate(replacement);
    }
    {
        planeslate::detail::BudgetAllocator document_budget(24576,true);ArduinoJson::JsonDocument document(&document_budget);
        const auto before=calls;
        assert(planeslate::detail::parse(document,"{\"aircraft\":[{\"flight\":\"SWR14\",\"lat\":47.4,\"lon\":8.5}],\"name\":\"Zürich\"}"));
        assert(calls>before&&document["aircraft"][0]["flight"]=="SWR14");
    }
    {
        planeslate::detail::BudgetAllocator document_budget(24576,true);ArduinoJson::JsonDocument document(&document_budget);
        const auto before=calls;fail=true;
        assert(!planeslate::detail::parse(document,"{\"required\":\"value\"}")&&document.overflowed()&&calls>before);
        fail=false; // Allocation failure must be returned, never retried in internal RAM.
    }
    std::cout<<"JSON allocator: external-only, failure preservation, budget and overflow passed\n";
}
