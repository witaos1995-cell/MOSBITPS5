// Mosbit Pasos v13 "Estable 16 dB" - DSP (Mosbit) - v12 + realce hasta +16 dB
// Medido con los 55 pasos rosados: el paso enemigo sube solo ~4 dB sobre el fondo (un momento
// cualquiera sube ~3), asi que un detector si/no se equivoca y al prender/apagar raspa.
// v12 no prende ni apaga nada: (1) nivelador en 3 bandas (baja lo fuerte, sube lo debil, lento)
// (2) realce de ataques continuo y proporcional, mayor cuanto mas debil es el golpe (pasos lejanos)
// Todo con la misma ganancia en L y R -> no cambia la direccion.
#pragma once
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <vector>
#include <atomic>
#include <algorithm>

namespace mpe {

struct Biquad {
    double b0=1,b1=0,b2=0,a1=0,a2=0, z1=0,z2=0;
    void lowpass(double fs,double f,double q){ double w=2*M_PI*f/fs,c=std::cos(w),s=std::sin(w)/(2*q),a0=1+s; b0=(1-c)/2/a0;b1=(1-c)/a0;b2=(1-c)/2/a0;a1=-2*c/a0;a2=(1-s)/a0; }
    void highpass(double fs,double f,double q){ double w=2*M_PI*f/fs,c=std::cos(w),s=std::sin(w)/(2*q),a0=1+s; b0=(1+c)/2/a0;b1=-(1+c)/a0;b2=(1+c)/2/a0;a1=-2*c/a0;a2=(1-s)/a0; }
    inline double tick(double x){ double y=b0*x+z1; z1=b1*x-a1*y+z2; z2=b2*x-a2*y; return y; }
    void reset(){ z1=z2=0; }
};
// Linkwitz-Riley 4: LP y HP suman plano (allpass)
struct LR4 { Biquad l1,l2,h1,h2; void set(double fs,double f){ l1.lowpass(fs,f,0.70710678); l2=l1; h1.highpass(fs,f,0.70710678); h2=h1; }
    inline void split(double x,double& lo,double& hi){ lo=l2.tick(l1.tick(x)); hi=h2.tick(h1.tick(x)); } void reset(){l1.reset();l2.reset();h1.reset();h2.reset();} };

class Engine {
public:
    std::atomic<float> amount{1.f};   // 0..1 -> realce de pasos 0..+12 dB
    std::atomic<float> sens{0.4f};    // 0..1 que tan debiles son los golpes que se realzan
    std::atomic<int>   meterStep{0};
    std::atomic<int>   stepCount{0};
    std::vector<double> triggers; std::vector<float> trigGainDb, trigPresDb, trigOver; bool logTriggers=false;
    double gainSum=0; long long gainN=0;   // estadistica pruebas

    Engine(){ setSampleRate(48000.0); }
    void setSampleRate(double fs){
        fs_=fs>0?fs:48000.0;
        for(int c=0;c<2;c++){ x1[c].set(fs_,200); x2[c].set(fs_,3000); ap[c].set(fs_,3000); }
        reset();
    }
    void reset(){
        for(int c=0;c<2;c++){ x1[c].reset(); x2[c].reset(); ap[c].reset(); }
        for(int b=0;b<3;b++){ env_[b]=1e-7; lg_[b]=1; }
        fE_=sE_=1e-7; tg_=1; samples_=0; lastCount_=-1000000; above_=false;
    }

    void process(float* L,float* R,int n){
        const float a=std::clamp(amount.load(),0.f,1.5f), k=std::clamp(sens.load(),0.f,1.f);
        const float maxT=12.f*a;                   // realce maximo del ataque (dB)
        const float loudDb=-14.f-10.f*(1.f-k);      // por encima de esto el golpe ya se oye: no se realza
        // nivelador por banda: objetivo, cuanto sube lo debil y cuanto baja lo fuerte
        const float tgt[3]={-30.f,-28.f,-36.f}, upMax[3]={3.f,std::min(6.f*a,7.f),std::min(4.f*a,5.f)}, gate[3]={-72.f,-72.f,-78.f};
        const float eA=c_(40.f), eR=c_(200.f);      // detector de nivel (lento: estable)
        const float gDn=c_(50.f), gUp=c_(300.f);     // la ganancia baja en 8 ms y vuelve en 250 ms
        const float fA=c_(0.8f), fR=c_(25.f), sA=c_(40.f), sR=c_(300.f);
        const float tA=c_(15.f), tR=c_(200.f);
        for(int i=0;i<n;i++){
            const double xl=L[i], xr=R?R[i]:L[i];
            double b[2][3];
            for(int c=0;c<2;c++){ const double x=c?xr:xl; double lo,rest,mid,hi,al,ah;
                x1[c].split(x,lo,rest); x2[c].split(rest,mid,hi); ap[c].split(lo,al,ah); b[c][0]=al+ah; b[c][1]=mid; b[c][2]=hi; }
            // 1) nivelador (misma ganancia L/R)
            for(int j=0;j<3;j++){
                const double p=std::max(b[0][j]*b[0][j],b[1][j]*b[1][j]);
                env_[j]= p>env_[j] ? p+eA*(env_[j]-p) : p+eR*(env_[j]-p);
                const float lv=10.f*std::log10((float)env_[j]+1e-14f);
                float gdb;
                if(lv>tgt[j]) gdb=-(lv-tgt[j])*(1.f-1.f/2.5f);                       // baja lo fuerte (2.5:1)
                else { gdb=std::min(upMax[j],(tgt[j]-lv)*0.5f);                         // sube lo debil
                       const float fade=std::clamp((lv-gate[j])/12.f,0.f,1.f); gdb*=fade; } // el silencio/ruido no se sube
                const float gl=std::pow(10.f,gdb/20.f);
                lg_[j]= gl<lg_[j] ? gl+gDn*(lg_[j]-gl) : gl+gUp*(lg_[j]-gl);
            }
            // 2) realce de ataques en la banda de pasos (200-3000 Hz + graves suaves)
            const double sm=0.5*(b[0][1]+b[1][1])*lg_[1] + 0.25*(b[0][0]+b[1][0])*lg_[0];
            const double ps=sm*sm;
            fE_= ps>fE_ ? ps+fA*(fE_-ps) : ps+fR*(fE_-ps);
            sE_= ps>sE_ ? ps+sA*(sE_-ps) : ps+sR*(sE_-ps);
            const float fdb=10.f*std::log10((float)fE_+1e-14f), sdb=10.f*std::log10((float)sE_+1e-14f);
            const float rise=std::max(0.f,fdb-sdb-1.5f);                        // cuanto sobresale el golpe
            const float weak=std::clamp((loudDb-fdb)/10.f,0.f,1.f);              // 1 = golpe debil/lejano
            const float alive=std::clamp((fdb+75.f)/10.f,0.f,1.f);               // no realzar ruido de fondo
            const float tdb=std::min(maxT, rise*std::max(1.f,a))*weak*alive;
            const float tl=std::pow(10.f,tdb/20.f);
            tg_= tl>tg_ ? tl+tA*(tg_-tl) : tl+tR*(tg_-tl);
            const double gm=lg_[1]*tg_, gl0=lg_[0]*std::sqrt(tg_), gh=lg_[2]*(1.0+0.5*(tg_-1.0));
            L[i]=(float)(b[0][0]*gl0+b[0][1]*gm+b[0][2]*gh); if(R) R[i]=(float)(b[1][0]*gl0+b[1][1]*gm+b[1][2]*gh);
            // contador para el grabador / indicador (no controla el audio)
            const bool on=tg_>1.6f; if(on&&!above_&&samples_-lastCount_>(long long)(0.12*fs_)){ stepCount.fetch_add(1,std::memory_order_relaxed); lastCount_=samples_; if(logTriggers) triggers.push_back(samples_/fs_); }
            above_=on; gainSum+=tg_; gainN++;
            samples_++;
        }
        meterStep = tg_>1.4f ? 1 : 0;
    }
private:
    float c_(float ms) const { return std::exp(-1.0f/(std::max(ms,0.01f)*0.001f*(float)fs_)); }
    double fs_=48000; LR4 x1[2],x2[2],ap[2];
    double env_[3]{}, lg_[3]{1,1,1}; double fE_=0,sE_=0,tg_=1; long long samples_=0,lastCount_=0; bool above_=false;
};
} // namespace mpe
