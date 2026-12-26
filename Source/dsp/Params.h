// Definición única de todos los parámetros (interfaz, host, presets y DSP usan esta tabla).
#pragma once
#include <array>
namespace dz {
enum Pid { InputGain, ScGain, Threshold, Ratio, Attack, Release, AutoRelease, Topology, Curve, Knee, Lookahead,
           PreOn, PreModel, PreAmount, PostOn, PostModel, PostAmount, Drive, SatAuto, Blend, ScHpf, ScLpf, Listen,
           DualMono, MidSide, Makeup, MakeupAuto, Mix, Bypass, NumParams };
enum Type { Float, Bool, Choice };
// mid = valor en el centro del recorrido (0 = lineal). choices separadas por '|'.
struct ParamDef { const char* id; const char* name; Type type; float min, max, step, mid, def, neutral; const char* unit; const char* choices; };
inline constexpr ParamDef kParams[NumParams] = {
 {"input_gain","Input Gain",Float,-24,12,0.1f,0,0,0,"dB",""},
 {"sc_gain","SC Gain",Float,-24,24,0.1f,0,0,0,"dB",""},
 {"threshold","Threshold",Float,-40,10,0.1f,0,-16,0,"dB",""},
 {"ratio","Ratio",Float,1,20,0.1f,4,4,1,":1",""},
 {"attack","Attack",Float,0.1f,100,0.01f,3.16f,10,10,"ms",""},
 {"release","Release",Float,10,2000,0.1f,141,150,100,"ms",""},
 {"auto_release","Auto Release",Bool,0,1,1,0,0,0,"","Off|On"},
 {"topology","Topology",Bool,0,1,1,0,0,0,"","Feed-Forward|Feed-Back"},
 {"curve","Curve",Choice,0,3,1,0,1,0,"","Clean|Vintage|Punch|Limiting"},
 {"knee","Knee",Choice,0,2,1,0,1,0,"","Hard|Medium|Soft"},
 {"lookahead","Lookahead",Bool,0,1,1,0,0,0,"","Off|On"},
 {"pre_on","Pre Saturation",Bool,0,1,1,0,1,0,"","Off|On"},
 {"pre_model","Pre Model",Bool,0,1,1,0,0,0,"","Tape|Tube"},
 {"pre_amount","Pre Amount",Float,0,100,1,0,100,100,"%",""},
 {"post_on","Post Saturation",Bool,0,1,1,0,1,0,"","Off|On"},
 {"post_model","Post Model",Bool,0,1,1,0,1,1,"","Tape|Tube"},
 {"post_amount","Post Amount",Float,0,100,1,0,70,100,"%",""},
 {"sat_drive","Drive",Float,0,100,1,0,30,0,"%",""},
 {"sat_auto","Drive Mode",Bool,0,1,1,0,0,0,"","Manual|Auto"},
 {"sc_blend","SC Blend",Float,0,100,1,0,0,0,"%",""},
 {"sc_hpf","SC HPF 120 Hz",Bool,0,1,1,0,1,0,"","Off|On"},
 {"sc_lpf","SC LPF 18 kHz",Bool,0,1,1,0,1,0,"","Off|On"},
 {"sc_listen","SC Listen",Bool,0,1,1,0,0,0,"","Off|On"},
 {"stereo_link","Stereo Mode",Bool,0,1,1,0,0,0,"","Stereo Link|Dual Mono"},
 {"mid_side","Mid/Side",Bool,0,1,1,0,0,0,"","Stereo|Mid/Side"},
 {"makeup","Makeup Gain",Float,-12,12,0.1f,0,4,0,"dB",""},
 {"makeup_auto","Makeup Mode",Bool,0,1,1,0,0,0,"","Manual|Auto"},
 {"mix","Dry/Wet",Float,0,100,1,0,100,100,"%",""},
 {"bypass","Bypass",Bool,0,1,1,0,0,0,"","Off|On"},
};
using Values = std::array<float, NumParams>;
inline Values presetValues(bool neutral) { Values v{}; for (int i = 0; i < NumParams; ++i) v[i] = neutral ? kParams[i].neutral : kParams[i].def; return v; }
inline constexpr int kOsFactors[9] = {1,2,4,8,16,32,64,128,264};
}
