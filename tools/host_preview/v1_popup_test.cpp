#include "v1_popup_policy.hpp"
#include <cassert>
int main(){
 V1PopupPolicy p;
 assert(p.show(true,0));
 p.dismiss(100);
 assert(!p.show(true,181));
 assert(!p.show(false,500));assert(!p.show(true,1000));
 assert(p.suppressed(60179));assert(!p.show(true,60179));
 assert(!p.show(true,60180));
 assert(!p.show(false,61000));assert(!p.show(false,64000));
 assert(p.show(true,64001));
 p.reset();p.dismiss(1200);assert(!p.show(true,61200));
 assert(!p.show(true,120000));assert(!p.show(false,120001));
 assert(!p.show(false,123001));assert(p.show(true,123002));
 p.reset();p.dismiss(0xfffffff0u);assert(!p.show(false,20));
 assert(!p.show(false,3020));assert(!p.show(true,3021));
 assert(p.show(true,60020));
}
