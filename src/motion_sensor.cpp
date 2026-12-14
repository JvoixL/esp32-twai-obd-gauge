#include "motion_sensor.hpp"
#include "drive_recorder.hpp"
#include <Wire.h>
#include <algorithm>
#include <cmath>

namespace {
constexpr uint8_t kAddress=0x6A;
constexpr float kDt=1.0f/208, kRadians=0.01745329252f;
int32_t readReg(void*,uint8_t reg,uint8_t* data,uint16_t length) {
  Wire.beginTransmission(kAddress); Wire.write(reg);
  if(Wire.endTransmission(false)!=0) return -1;
  if(Wire.requestFrom(kAddress,uint8_t(length),uint8_t(true))!=length) return -1;
  for(uint16_t i=0;i<length;++i) data[i]=Wire.read();
  return 0;
}
int32_t writeReg(void*,uint8_t reg,const uint8_t* data,uint16_t length) {
  Wire.beginTransmission(kAddress); Wire.write(reg); Wire.write(data,length); return Wire.endTransmission()==0?0:-1;
}
float norm(const float* a) { return sqrtf(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]); }
}

bool MotionSensor::begin() {
  context_.read_reg=readReg; context_.write_reg=writeReg; context_.mdelay=delay;
  auto& d=model_.data; uint8_t id=0;
  if(ism330dhcx_device_id_get(&context_,&id)!=0 || id!=ISM330DHCX_ID) return d.imu_online=false;
  if(ism330dhcx_reset_set(&context_,1)!=0) return false;
  uint8_t reset=1; const uint32_t start=millis();
  while(reset && millis()-start<100) { delay(1); if(ism330dhcx_reset_get(&context_,&reset)!=0) return false; }
  if(reset) return false;
  int32_t error=ism330dhcx_block_data_update_set(&context_,1);
  error|=ism330dhcx_auto_increment_set(&context_,1);
  error|=ism330dhcx_xl_full_scale_set(&context_,ISM330DHCX_4g);
  error|=ism330dhcx_gy_full_scale_set(&context_,ISM330DHCX_500dps);
  error|=ism330dhcx_xl_data_rate_set(&context_,ISM330DHCX_XL_ODR_208Hz);
  error|=ism330dhcx_gy_data_rate_set(&context_,ISM330DHCX_GY_ODR_208Hz);
  error|=ism330dhcx_xl_filter_lp2_set(&context_,1);
  error|=ism330dhcx_fifo_xl_batch_set(&context_,ISM330DHCX_XL_BATCHED_AT_208Hz);
  error|=ism330dhcx_fifo_gy_batch_set(&context_,ISM330DHCX_GY_BATCHED_AT_208Hz);
  error|=ism330dhcx_fifo_mode_set(&context_,ISM330DHCX_STREAM_MODE);
  d.imu_online=error==0; enabled_=true; initialized_=false; rate_at_=millis();
  return d.imu_online;
}

void MotionSensor::map(const float* in,float* out) const {
  const auto& c=model_.config;
  float forward[3]={},up[3]={};
  forward[c.imu_forward/2]=c.imu_forward%2?-1:1;
  up[c.imu_up/2]=c.imu_up%2?-1:1;
  const float left[3]={up[1]*forward[2]-up[2]*forward[1],up[2]*forward[0]-up[0]*forward[2],up[0]*forward[1]-up[1]*forward[0]};
  out[0]=out[1]=out[2]=0;
  for(int i=0;i<3;++i){out[0]+=forward[i]*in[i];out[1]+=left[i]*in[i];out[2]+=up[i]*in[i];}
}

void MotionSensor::update(bool buzzer_busy) {
  auto& d=model_.data; auto& c=model_.config; const uint32_t now=millis();
  if(buzzer_busy) quiet_after_=now+80;
  d.imu_interference=buzzer_busy || int32_t(now-quiet_after_)<0;
  d.imu_calibrated=c.imu_calibrated;
  if(!d.imu_online) return;
  const uint8_t orientation=c.imu_forward*6+c.imu_up;if(orientation!=orientation_){orientation_=orientation;initialized_=false;calibrating_=false;forward_started_=0;d.imu_valid=false;d.longitudinal_g=d.lateral_g=d.vertical_g=0;}
  if(forward_flip_pending_&&model_.stationary()){forward_flip_pending_=false;c.imu_forward^=1;c.imu_calibrated=0;memset(c.gyro_bias,0,sizeof(c.gyro_bias));memset(c.accel_bias,0,sizeof(c.accel_bias));c.pitch_zero=c.roll_zero=0;model_.save();model_.notice="前向已翻转，请再次静止校准";}
  const bool requested_enabled=c.imu_enabled&&!suspended_;
  if(requested_enabled!=enabled_) {
    enabled_=requested_enabled; initialized_=false;
    ism330dhcx_xl_data_rate_set(&context_,enabled_?ISM330DHCX_XL_ODR_208Hz:ISM330DHCX_XL_ODR_OFF);
    ism330dhcx_gy_data_rate_set(&context_,enabled_?ISM330DHCX_GY_ODR_208Hz:ISM330DHCX_GY_ODR_OFF);
    ism330dhcx_fifo_mode_set(&context_,ISM330DHCX_BYPASS_MODE);
    if(enabled_) ism330dhcx_fifo_mode_set(&context_,ISM330DHCX_STREAM_MODE);
  }
  if(!enabled_) {d.imu_valid=false;d.imu_hz=0;return;}
  if(model_.calibrate_imu) {
    model_.calibrate_imu=false;
    if(!model_.moving()) { calibrating_=true; calibration_count_=0; memset(cal_acc_,0,sizeof(cal_acc_));memset(cal_gyro_,0,sizeof(cal_gyro_));memset(cal_square_,0,sizeof(cal_square_)); model_.notice="保持静止约3秒"; }
  }
  if(model_.zero_level) {model_.zero_level=false;if(!model_.moving() && d.imu_valid){c.pitch_zero+=d.pitch;c.roll_zero+=d.roll;model_.save();model_.notice="水平零点已保存";}}
  if(model_.calibrate_forward) {model_.calibrate_forward=false;if(model_.stationary() && c.imu_calibrated){forward_started_=now;forward_x_=forward_y_=0;forward_count_=0;model_.notice="已就绪：平稳直线前进";}else model_.notice="需要有效零车速和静止校准";}
  if(now-last_poll_<4) return; last_poll_=now;
  uint16_t count=0; uint8_t overrun=0;
  if(ism330dhcx_fifo_data_level_get(&context_,&count)!=0 || ism330dhcx_fifo_ovr_flag_get(&context_,&overrun)!=0){++d.imu_errors;d.imu_valid=false;return;}
  d.fifo_level=count;
  if(overrun || count>128) {++d.fifo_overruns;initialized_=false;d.imu_valid=false;ism330dhcx_fifo_mode_set(&context_,ISM330DHCX_BYPASS_MODE);ism330dhcx_fifo_mode_set(&context_,ISM330DHCX_STREAM_MODE);return;}
  for(uint16_t i=0;i<count;++i) {
    // TAG (0x78) and XYZ (0x79..0x7e) are contiguous and auto-increment is
    // enabled. One 7-byte burst halves the I2C transaction count versus the
    // vendor helpers' separate tag and payload reads.
    uint8_t burst[7];
    if(readReg(nullptr,ISM330DHCX_FIFO_DATA_OUT_TAG,burst,sizeof(burst))!=0){++d.imu_errors;d.imu_valid=false;break;}
    const auto tag=static_cast<ism330dhcx_fifo_tag_t>(burst[0]>>3);const uint8_t* raw=burst+1;
    int16_t values[3];for(int a=0;a<3;++a)values[a]=int16_t(uint16_t(raw[a*2]) | uint16_t(raw[a*2+1])<<8);
    if(tag==ISM330DHCX_GYRO_NC_TAG)for(int a=0;a<3;++a)gyro_[a]=ism330dhcx_from_fs500dps_to_mdps(values[a])/1000;
    else if(tag==ISM330DHCX_XL_NC_TAG) {float acc[3];for(int a=0;a<3;++a)acc[a]=ism330dhcx_from_fs4g_to_mg(values[a])/1000;sample(acc,gyro_,d.imu_interference);++d.imu_samples;if(recorder_)recorder_->sensorSample(now-uint32_t(((count-i-1)/2)*1000.0f/(d.imu_hz>150&&d.imu_hz<300?d.imu_hz:208.0f)));}
  }
  if(millis()-d.imu_updated_at>250) d.imu_valid=false;
  if(now-rate_at_>=1000){d.imu_hz=(d.imu_samples-rate_samples_)*1000.0f/(now-rate_at_);rate_at_=now;rate_samples_=d.imu_samples;}
  if(now-last_temperature_>=1000){int16_t raw;if(!ism330dhcx_temperature_raw_get(&context_,&raw))d.imu_temperature=ism330dhcx_from_lsb_to_celsius(raw);last_temperature_=now;}
  if(forward_started_ && now-forward_started_>15000) {forward_started_=0;model_.notice="前进方向采样超时，请重试";}
}

void MotionSensor::sample(const float* raw_a,const float* raw_g,bool contaminated) {
  auto& d=model_.data;auto& c=model_.config;
  if(contaminated){d.imu_valid=false;return;}
  float a[3],g[3];map(raw_a,a);map(raw_g,g);
  if(calibrating_) {
    if(model_.moving() || fabsf(norm(a)-1)>0.12f || norm(g)>4){calibrating_=false;model_.notice="校准取消：检测到移动";return;}
    for(int i=0;i<3;++i){cal_acc_[i]+=a[i];cal_square_[i]+=a[i]*a[i];cal_gyro_[i]+=g[i];}
    if(++calibration_count_>=624) {
      float mean[3],variance=0;for(int i=0;i<3;++i){mean[i]=cal_acc_[i]/624;variance+=cal_square_[i]/624-mean[i]*mean[i];}
      calibrating_=false;
      if(variance>0.003f){model_.notice="校准失败：振动过大";return;}
      const float magnitude=norm(mean);
      for(int i=0;i<3;++i){c.gyro_bias[i]=cal_gyro_[i]/624;c.accel_bias[i]=mean[i]-mean[i]/magnitude;}
      c.pitch_zero=atan2f(-mean[0],sqrtf(mean[1]*mean[1]+mean[2]*mean[2]))/kRadians;
      c.roll_zero=atan2f(mean[1],mean[2])/kRadians;c.imu_calibrated=1;model_.save();initialized_=false;model_.notice="静止校准已保存";
    }
    d.imu_valid=false;return;
  }
  for(int i=0;i<3;++i){a[i]-=c.accel_bias[i];g[i]=(g[i]-c.gyro_bias[i])*kRadians;}
  const float magnitude=norm(a);
  if(!initialized_){
    if(magnitude<0.8f || magnitude>1.2f)return;
    const float roll=atan2f(a[1],a[2]),pitch=atan2f(-a[0],sqrtf(a[1]*a[1]+a[2]*a[2]));
    q_[0]=cosf(roll/2)*cosf(pitch/2);q_[1]=sinf(roll/2)*cosf(pitch/2);q_[2]=cosf(roll/2)*sinf(pitch/2);q_[3]=-sinf(roll/2)*sinf(pitch/2);initialized_=true;
  }
  const float sample_dt=d.imu_hz>150&&d.imu_hz<300?1.0f/d.imu_hz:kDt;
  float w=q_[0],x=q_[1],y=q_[2],z=q_[3];
  const float gravity[3]={2*(x*z-w*y),2*(w*x+y*z),w*w-x*x-y*y+z*z};
  // Slow gravity correction only near 1 g; gyro carries dynamic attitude.
  if(fabsf(magnitude-1)<0.05f) {
    g[0]+=0.4f*(a[1]*gravity[2]-a[2]*gravity[1])/magnitude;
    g[1]+=0.4f*(a[2]*gravity[0]-a[0]*gravity[2])/magnitude;
    g[2]+=0.4f*(a[0]*gravity[1]-a[1]*gravity[0])/magnitude;
  }
  q_[0]+=(-x*g[0]-y*g[1]-z*g[2])*sample_dt/2;q_[1]+=(w*g[0]+y*g[2]-z*g[1])*sample_dt/2;
  q_[2]+=(w*g[1]-x*g[2]+z*g[0])*sample_dt/2;q_[3]+=(w*g[2]+x*g[1]-y*g[0])*sample_dt/2;
  const float qnorm=sqrtf(q_[0]*q_[0]+q_[1]*q_[1]+q_[2]*q_[2]+q_[3]*q_[3]);for(float& v:q_)v/=qnorm;
  w=q_[0];x=q_[1];y=q_[2];z=q_[3];
  d.roll=atan2f(2*(w*x+y*z),1-2*(x*x+y*y))/kRadians-c.roll_zero;
  d.pitch=asinf(std::max(-1.0f,std::min(1.0f,2*(w*y-z*x))))/kRadians-c.pitch_zero;
  const float alpha=c.imu_filter==0?0.45f:c.imu_filter==1?0.32f:0.18f;
  d.longitudinal_g+=alpha*(a[0]-gravity[0]-d.longitudinal_g);
  d.lateral_g+=alpha*(a[1]-gravity[1]-d.lateral_g);
  d.vertical_g+=alpha*(a[2]-gravity[2]-d.vertical_g);
  const uint32_t sample_now=millis();
  if(!d.motion_trail_at||sample_now-d.motion_trail_at>=32){
    d.motion_trail_at=sample_now;
    auto& point=d.motion_trail[d.motion_trail_head];
    point.lateral_mg=int16_t(constrain(lroundf(d.lateral_g*1000.f),-32768l,32767l));
    point.longitudinal_mg=int16_t(constrain(lroundf(d.longitudinal_g*1000.f),-32768l,32767l));
    point.at=sample_now;
    d.motion_trail_head=(d.motion_trail_head+1)%VehicleData::kMotionTrailCount;
  }
  d.imu_updated_at=sample_now;d.imu_valid=c.imu_calibrated;
  if(forward_started_ && model_.data.speed_kph.fresh(millis(),2000) && model_.data.speed_kph.value>3 && fabsf(g[2])<0.04f) {
    if(fabsf(d.longitudinal_g)>0.08f){forward_x_+=d.longitudinal_g;forward_y_+=d.lateral_g;++forward_count_;}
    if(forward_count_>=100){forward_started_=0;if(fabsf(forward_y_)>fabsf(forward_x_)*0.3f)model_.notice="方向确认失败：请保持直线";else if(forward_x_<0){forward_flip_pending_=true;model_.notice="前向相反，停车后保存并重新校准";}else model_.notice="前进方向确认正确";}
  }
}
