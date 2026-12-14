#pragma once
#include "event_context.hpp"
inline void checkEventContext(){
  VehicleData d;
  auto c=event_context::capture(d,1000,2,3);assert(c.flags==0&&event_context::matches(c,2,3,1000));
  d.clock_sync_at=1000;d.hour=23;d.minute=59;d.second=59;
  c=event_context::capture(d,3000,2,3);assert(c.flags==1&&c.seconds==1);
  assert(event_context::matches(c,2,3,3000));
  assert(!event_context::matches(c,3,3,3000)&&!event_context::matches(c,2,4,3000)&&!event_context::matches(c,2,3,3001));
  c.seconds^=2;assert(!event_context::matches(c,2,3,3000));
  c=event_context::capture(d,122000,2,3);assert(c.flags==0);
  d.hour=255;c=event_context::capture(d,3000,2,3);assert(c.flags==0);
  EventContext old={};assert(!event_context::matches(old,0,0,0));
  printf("Event clock: unknown, midnight rollover, stale sync, CRC and slot identity passed\n");
}
