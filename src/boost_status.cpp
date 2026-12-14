#include "gauge_ui.hpp"
#include "ui_fonts.hpp"

void GaugeUi::drawBoostStatus(const MetricView& metric,int y){
  if(metric.source!=&data_.boost_bar_abs||data_.boost_bar_abs.fresh(millis(),8000))return;
  const char* status="缺少增压压力";
  canvas_.setFont(&ui_fonts::caption);canvas_.setTextDatum(lgfx::textdatum_t::top_right);canvas_.setTextColor(0xBDF7);
  canvas_.drawString(status,profile::kWidth-16,y+2);
}
