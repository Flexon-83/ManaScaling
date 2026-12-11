#include "../src/Scaling.hpp"
#include <cassert>
#include <iostream>
int main() {
    using namespace ManaScaling;
    Settings s;
    assert(Multiplier(10,s)==1.0);
    assert(Multiplier(0,s)==1.0);
    assert(Damage(100,Multiplier(50,s))==140.0f);
    assert(Damage(100,Multiplier(100,s))==190.0f);
    assert(Damage(100,Multiplier(200,s))==290.0f);
    assert(Damage(500,Multiplier(300,s))==1950.0f);
    assert(Damage(0,Multiplier(300,s))==0.0f);
    assert(Damage(-10,Multiplier(300,s))==-10.0f);
    assert(IsRune(true,false));
    assert(!IsRune(true,true));
    assert(!IsRune(false,false));
    s.enabled=false; assert(Multiplier(100,s)==1.0);
    s.enabled=true; s.percent=0.5; assert(Damage(100,Multiplier(210,s))==200.0f);
    std::cout << "All scaling tests passed.\n";
}

