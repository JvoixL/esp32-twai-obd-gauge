#pragma once
#include <vector>
inline void checkPixelUi(GaugeUi& ui,GaugeModel& model,VehicleData& data){
  using namespace pixel_gauge;
  // Slim numeral masks restored from the approved candidate atlas.
  const auto& six=digit('6');const auto& nine=digit('9');
  assert(six.rows[4]==0x00FC0000u&&six.rows[16]==0x00FC003Fu);
  assert(nine.rows[16]==0x003FFFFFu);
  for(char c='0';c<='9';++c){const auto& g=digit(c);
    for(int y=0;y<32;y+=2){assert(g.rows[y]==g.rows[y+1]);
      for(int x=0;x<g.width;x+=2)assert(((g.rows[y]>>x)&3)==0||((g.rows[y]>>x)&3)==3);
    }
  }
  // Top-left cell anchors: screen / divider clearance is 2 native pixels.
  const int anchors[3][4][2]={{{12,12},{12,123},{0,0},{0,0}},
    {{12,12},{12,123},{252,123},{0,0}},{{12,12},{252,12},{12,123},{252,123}}};
  for(int count=2;count<=4;++count)for(int w:{320,480}){
    const int h=w==480?222:170;const auto frame=layout(count,w,h);
    for(int i=0;i<count;++i){const auto& r=frame.cells[i].label;
      assert(r.x==anchors[count-2][i][0]*w/480&&r.y==anchors[count-2][i][1]*h/222);
      assert(r.x+r.w<=w&&r.y+r.h<=h);
    }
  }
  // All labels must be exact square logical pixels at every requested size.
  // This checks the actual LovyanGFX output, including fractional-size requests.
  for(int height:{10,13,16,18,20,21,25,30})for(const auto& g:monogram){
    const int scale=std::max(1,height/7),x0=3,y0=5;
    ui.canvas_.fillScreen(TFT_BLACK);const char text[]={g.code,0};
    label(ui.canvas_,text,x0,y0,height,TFT_WHITE);
    assert(labelWidth(text,height)==5*scale);
    for(int y=0;y<36;++y)for(int x=0;x<40;++x){
      const int gx=(x-x0)/scale,gy=(y-y0)/scale;
      const bool on=x>=x0&&y>=y0&&gx<5&&gy<7&&(g.rows[gy]&(1u<<gx));
      assert(ui.canvas_.readPixel(x,y)==(on?TFT_WHITE:TFT_BLACK));
    }
  }
  const auto& o=*letter('O');for(int y=0;y<10;++y){
    assert(o.rows[y]==o.rows[9-y]);
    for(int x=0;x<8;++x)assert(bool(o.rows[y]&(1u<<x))==bool(o.rows[y]&(1u<<(7-x))));
  }
  for(char c:{'L','P','R'})for(int y=0;y<10;++y)assert((letter(c)->rows[y]&0xC0)==0xC0);
  // A real V6 byte layout, including padding before the old checksum.
  constexpr size_t prefix=offsetof(GaugeConfig,pixel_color);
  static_assert(prefix==offsetof(GaugeConfig,gear_color)+4,"V6 padding preserved");
  Preferences::storage.clear();model.defaults();model.config.bar_color=0x07FF;
  model.config.gear_color=0xFFE0;model.config.custom_metrics[0]=5;model.config.encoder_reverse=1;
  std::vector<uint8_t> legacy(prefix+4);memcpy(legacy.data(),&model.config,prefix);
  uint32_t schema=6;memcpy(legacy.data(),&schema,4);uint32_t hash=fixtureHash(legacy.data(),prefix);memcpy(legacy.data()+prefix,&hash,4);
  Preferences prefs;prefs.begin("obd-gauge",false);prefs.putBytes("config-v6",legacy.data(),legacy.size());
  VehicleData d;GaugeModel migrated(d);migrated.begin();
  assert(migrated.config.schema==14&&migrated.config.pixel_color==0xFFFF&&migrated.config.gear_color==0xFFE0);
  assert(migrated.config.bar_color==0x07FF&&migrated.config.encoder_reverse==1&&migrated.config.custom_metrics[0]==5);
  std::vector<uint8_t> retained(legacy.size());prefs.getBytes("config-v6",retained.data(),retained.size());assert(retained==legacy);
  migrated.config.pixel_color=0xF81F;assert(migrated.save());GaugeModel reloaded(d);reloaded.begin();assert(reloaded.config.pixel_color==0xF81F);
  NumberState n;n.update(5,"14.20",true,1000,1000);assert(!n.rolling);
  n.update(5,"14.30",true,2000,2000);assert(!n.rolling&&n.old=="14.30");
  n.update(5,"14.40",true,2020,2020);assert(!n.rolling&&n.text=="14.40");
  n.update(5,"14.50",true,3000,3000);assert(!n.rolling);
  n.update(5,"14.50",true,3000,3160);assert(!n.rolling);
  n.update(5,"--",false,3000,8001);assert(!n.rolling);
  for(int id=0;id<kMetricCount;++id){n=NumberState{};n.update(id,"100",true,1000,1000);
    n.update(id,"101",true,2000,2000);assert(!n.rolling);
    n.update(id,"180",true,3000,3000);assert(!n.rolling&&n.old=="180");}
  RpmState r;r.update(1000,true,20,0,8000,1000);r.update(6000,true,20,0,8000,1016);
  assert(r.lit==15&&r.lit==r.target&&!r.trail);for(int t=1032;t<=1128;t+=16)r.update(6000,true,20,0,8000,t);
  assert(r.lit==r.target&&!r.trail);r.update(800,true,20,0,8000,1130);assert(r.lit==2&&!r.trail);
  r.update(0,false,20,0,8000,1200);assert(r.lit==0&&!r.valid);
  model.defaults();model.config.style=2;model.config.page_return=0;data.speed_kph.set(0,millis());
  ui.setPage(4);data.speed_kph.set(-0.03f,millis());ui.render(true);
  assert(ui.pixel_numbers_[0].text=="0");
  data.speed_kph.set(0,millis());
  ui.setPage(kSettingsPage);ui.settings_open_=true;auto& menu=ui.menu_;
  menu.group_=4;menu.row_=8;menu.editing_=false;menu.confirm();menu.navigate(1);menu.back();assert(model.config.pixel_color==0xFFFF);
  menu.confirm();menu.navigate(1);menu.confirm();assert(model.config.pixel_color==0);
  menu.confirm();menu.navigate(1);menu.confirm();assert(model.config.pixel_color==TFT_RED);
  data.speed_kph.set(30,millis());menu.confirm();assert(menu.editing_);menu.back();
  data.speed_kph.set(0,millis());save(ui,"pixel-font-color-menu");
  model.config.pixel_color=0xFFFF;ui.setPage(kCustomPage);
  data.speed_kph.set(88,millis());data.rpm.set(3200,millis());data.coolant_c.set(92,millis());data.battery_v.set(14.2,millis());
  const uint8_t ids[]={4,3,0,5};memcpy(model.config.custom_metrics,ids,4);
  for(int cells=2;cells<=4;++cells){model.config.custom_cells=cells;save(ui,"pixel-"+std::to_string(cells));}
  model.config.pixel_color=0x07FF;save(ui,"pixel-4-cyan");model.config.pixel_color=0;model.config.bar_color=0xFD20;save(ui,"pixel-4-follow-bar");
  model.config.pixel_color=0xFFFF;model.config.bar_color=0x147F;model.config.custom_cells=2;
  model.config.custom_metrics[0]=5;model.config.custom_metrics[1]=3;
  ui.setPage(0);ui.render(true);ui.setPage(kCustomPage);save(ui,"pixel-animation-000");
  preview_now+=1000;data.battery_v.set(14.3,millis());data.rpm.set(4000,millis());
  for(int t=0;t<=192;t+=16){if(t)preview_now+=16;save(ui,"pixel-animation-"+std::to_string(t+1000));}
  assert(!ui.pixel_numbers_[0].rolling&&!ui.pixel_numbers_[1].rolling);
  data.rpm.set(800,millis());save(ui,"pixel-rpm-falling");assert(!ui.pixel_rpm_[1].trail);
  // Cached and uncached frames at the same animation time must be identical.
  preview_now+=1000;data.battery_v.set(14.4,millis());ui.render(true);preview_now+=64;
  const size_t bytes=profile::kWidth*profile::kHeight*2;std::vector<uint8_t> reference(bytes);
  ui.static_cache_enabled_=false;ui.render(true);memcpy(reference.data(),ui.canvas_.getBuffer(),bytes);
  ui.static_cache_enabled_=true;ui.render(true);assert(!memcmp(reference.data(),ui.canvas_.getBuffer(),bytes));
  data.battery_v.valid=false;save(ui,"pixel-stale");assert(!ui.pixel_numbers_[0].rolling);
  // Exercise all metrics, signs and precisions in each supported grid size.
  for(int cells=2;cells<=4;++cells)for(int id=0;id<kMetricCount;++id){model.config.custom_cells=cells;
    for(auto& m:model.config.custom_metrics)m=id;ui.render(true);
  }
  model.config.custom_cells=4;const uint8_t extremes[]={6,22,1,21};memcpy(model.config.custom_metrics,extremes,4);
  data.battery_a.set(-79.9,millis());data.torque_nm.set(499.9,millis());data.oil_c.set(159.9,millis());data.boost_bar_gauge.set(1.99,millis());
  save(ui,"pixel-4-extremes");
  model.config.custom_cells=2;model.config.custom_metrics[0]=3;model.config.custom_metrics[1]=4;
  data.rpm.set(8000,millis());save(ui,"pixel-rpm-zones");
  const auto bar=layout(2,profile::kWidth,profile::kHeight).cells[0].bar;
  const int bw=bar.w,segments=bw/12,by=bar.y;
  assert(ui.canvas_.readPixel(bar.x+1,by+1)==model.config.bar_color);
  bool yellowSeen=false,redSeen=false;
  for(int i=0;i<segments;++i){const auto c=ui.canvas_.readPixel(bar.x+1+i*bw/segments,by+1);
    yellowSeen|=c==0xFFE0;redSeen|=c==TFT_RED;
  }
  assert(yellowSeen&&redSeen);
  data.rpm.set(0,millis());ui.render(true);preview_now+=120;ui.render(true);
  for(int i=0;i<segments;++i)assert(ui.canvas_.readPixel(bar.x+1+i*bw/segments,by+1)==0x29E9);
  // Every grid now shares aligned headers, centered values and quiet dividers.
  assert(layout(2,480,222).lines[0].y==110&&!layout(2,480,222).cells[0].centered);
  assert(layout(3,480,222).lines[0].y==110&&layout(3,480,222).cells[0].value.w==456);
  assert(layout(4,480,222).lines[0].w==1&&layout(4,480,222).lines[1].y==110);
  for(int count=2;count<=4;++count)for(const auto& c:layout(count,480,222).cells)
    if(c.bar.w)assert(c.bar.h==10&&c.value.y+c.value.h<c.bar.y);
  assert(width("-79.9",42)==174&&labelWidth("km/h",14)==46);
  assert(labelWidth("°C",14)==22&&monoGlyph('0')->rows[2]==25);
  assert(model.foregroundPages(6)==((1u<<6)|(1u<<3)));
  data.speed_kph.set(88,millis());data.rpm.set(3200,millis());data.coolant_c.set(92,millis());
  data.boost_bar_gauge.set(.8,millis());data.oil_c.set(110,millis());data.battery_v.set(14.1,millis());
  model.config.custom_cells=2;model.config.custom_metrics[0]=4;model.config.custom_metrics[1]=3;save(ui,"reference-A");
  data.rpm.set(6200,millis());model.config.custom_cells=3;model.config.custom_metrics[0]=3;model.config.custom_metrics[1]=21;model.config.custom_metrics[2]=0;save(ui,"reference-B");
  model.config.custom_cells=4;const uint8_t refC[]={21,0,1,5};memcpy(model.config.custom_metrics,refC,4);save(ui,"reference-C");
  data.engaged_gear=4;data.clutch_pressed=data.waiting_for_gear=false;data.gear_updated_at=data.clutch_updated_at=millis();
  ui.setPage(6);save(ui,"reference-D");
  ui.canvas_.fillScreen(TFT_BLACK);NumberState atlas;atlas.text="0123456789";
  number(ui.canvas_,atlas,12,12,50,TFT_WHITE,millis());
  label(ui.canvas_,"SPEED RPM BOOST TEMP OIL VOLT",12,80,20,TFT_WHITE);
  atlas.text="88";number(ui.canvas_,atlas,20,120,90,TFT_WHITE,millis());
  atlas.text="0.8";number(ui.canvas_,atlas,180,140,65,0x07FF,millis());
  atlas.text="14.1";number(ui.canvas_,atlas,320,150,50,0x07E0,millis());
  save(ui,"reference-font-atlas",false);
  ui.canvas_.fillScreen(TFT_BLACK);
  label(ui.canvas_,"O R P L S",12,12,40,TFT_WHITE);
  label(ui.canvas_,"ABCDEFGHIJKLMNOPQRSTUVWXYZ",12,68,10,TFT_WHITE);
  label(ui.canvas_,"SPEED RPM BOOST",12,102,20,TFT_WHITE);
  label(ui.canvas_,"TEMP OIL VOLT GEAR",12,142,20,TFT_WHITE);
  save(ui,"pixel-crisp-labels",false);
  model.config.style=1;data.engaged_gear=0;ui.setPage(6);save(ui,"big-bar-neutral-short");
  // Neutral is five centered dots using the same geometry as a single digit.
  const int left=profile::kLargeDisplay?342:223;int minx=left,maxx=-1,peak_y=0,peak=0;
  const auto neutralColor=model.config.gear_color?model.config.gear_color:model.config.bar_color;
  for(int y=8;y<profile::kHeight-8;++y){int row=0;for(int x=8;x<left-2;++x)
    if(ui.canvas_.readPixel(x,y)==neutralColor){minx=std::min(minx,x);maxx=std::max(maxx,x);++row;}
    if(row>peak){peak=row;peak_y=y;}}
  int runs=0;bool active=false;
  for(int x=8;x<left-2;++x){const bool on=ui.canvas_.readPixel(x,peak_y)==neutralColor;
    if(on&&!active)++runs;active=on;}
  assert(runs==5&&maxx>=minx&&std::abs(minx+maxx-left-6)<=4);
  printf("Pixel UI: migration / font controls / immediate numeric refresh / RPM state / cached rendering / grids passed\n");
}
