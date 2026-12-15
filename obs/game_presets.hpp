#pragma once
#include <array>
#include <string_view>
#include <cstddef>
namespace jkps {
// Suggested keyboard bindings are explicitly labelled. These are presentation
// presets, not game integrations or claims about a physical controller mapping.
struct GamePreset {
  const char *id,*name,*keys,*positions,*colors;
  size_t inputs;
  int columns,width,height,trail,history;
  bool holds;
  const char *style,*animation;
  bool graph,counts;
  const char* trail_fx="solid";
};
inline constexpr std::array game_presets{
  GamePreset{"usc","Sound Voltex / USC · keyboard",
    "w:VOL L−,e:VOL L+,o:VOL R−,p:VOL R+,d:BT A,f:BT B,j:BT C,k:BT D,c:FX L,m:FX R",
    "0:0,1:0,2:0,3:0,0:1,1:1,2:1,3:1,0:2:2,2:2:2",
    "#167E9F,#167E9F,#AE3D87,#AE3D87,#667C95,#667C95,#667C95,#667C95,#A67A28,#A67A28",
    10,4,80,46,36,4,true,"solid","lane_strobe",false,false,"ribbon"},
  GamePreset{"clone_hero","Clone Hero · keyboard",
    "a:GREEN,s:RED,j:YELLOW,k:BLUE,l:ORANGE,Up:STR ↑,Down:STR ↓,h:STAR,semicolon:WHAMMY",
    "0:0,1:0,2:0,3:0,4:0,0:1,1:1,2:1,3:1:2",
    "#2A8B48,#C03A3A,#A17C19,#3272C4,#B65D26,#68798E,#68798E,#7758B8,#7758B8",
    9,5,72,48,40,5,true,"capsule","pop",false,false,"ribbon"},
  GamePreset{"muse_dash","Muse Dash · air / ground (D F / J K)",
    "d:AIR D,f:AIR F,j:LAND J,k:LAND K","0:0,1:0,0:1,1:1",
    "#A74D96,#A74D96,#268B9C,#268B9C",4,2,150,54,40,4,true,"soft","bounce",true,true,"particles"},
  GamePreset{"pump_single","Pump / OutFox · 5-panel (map numpad)",
    "KP_7:↖,KP_9:↗,KP_5:●,KP_1:↙,KP_3:↘","0:0,2:0,1:1,0:2,2:2",
    "#BB444A,#BB444A,#AB872B,#3869B7,#3869B7",5,3,68,64,0,4,true,"solid","flash",false,false,"solid"},
  GamePreset{"pump_double","Pump / OutFox · 10-panel (map keys)",
    "q:↖,e:↗,s:●,z:↙,c:↘,u:↖,o:↗,k:●,m:↙,period:↘",
    "0:0,2:0,1:1,0:2,2:2,3:0,5:0,4:1,3:2,5:2",
    "#BB444A,#BB444A,#AB872B,#3869B7,#3869B7,#BB444A,#BB444A,#AB872B,#3869B7,#3869B7",
    10,6,54,54,0,4,true,"solid","flash",false,false,"solid"},
  GamePreset{"dance_pad","DDR / ITG · spatial 4-panel (arrows)",
    "Left:←,Down:↓,Up:↑,Right:→","0:1,1:2,1:0,2:1",
    "#9550B0,#3279B9,#3279B9,#9550B0",4,3,68,58,0,4,true,"solid","edge_pulse",false,false,"solid"},
  GamePreset{"dance_double","DDR / ITG · spatial 8-panel (map keys)",
    "a:←,s:↓,w:↑,d:→,j:←,k:↓,i:↑,l:→","0:1,1:2,1:0,2:1,3:1,4:2,4:0,5:1",
    "#9550B0,#3279B9,#3279B9,#9550B0,#9550B0,#3279B9,#3279B9,#9550B0",
    8,6,54,54,0,4,true,"solid","edge_pulse",false,false,"solid"},
  GamePreset{"quaver4","Quaver / Etterna · 4K (map D F J K)",
    "d:D,f:F,j:J,k:K","","#2A819B,#536AB4,#536AB4,#2A819B",
    4,4,70,52,96,4,true,"soft","punch",true,true,"segmented"},
  GamePreset{"quaver7","Quaver · 7K (map S D F Space J K L)",
    "s:S,d:D,f:F,space:SP,j:J,k:K,l:L","","#2A819B,#536AB4,#2A819B,#A77D2D,#2A819B,#536AB4,#2A819B",
    7,7,54,52,96,4,true,"soft","punch",true,true,"segmented"},
  GamePreset{"fnf","Friday Night Funkin' · WASD",
    "a:←,s:↓,w:↑,d:→","","#9D469C,#287FA9,#3C8D52,#B74454",
    4,4,78,66,64,4,true,"soft","bounce",true,true,"ghost"},
  GamePreset{"rhythm_doctor","Rhythm Doctor · Space",
    "space:PULSE","","#B94B60",1,1,160,64,48,6,false,"capsule","edge_pulse",false,false,"wave"},
  GamePreset{"adofai","A Dance of Fire and Ice · two-key (map F J)",
    "f:F,j:J","","#B95140,#327EB5",2,2,150,70,48,4,false,"capsule","pop",false,true,"sparks"},
  GamePreset{"djmax6","DJMAX · 6B + side tracks (map keys)",
    "Shift_L:SIDE L,s:S,d:D,f:F,j:J,k:K,l:L,Shift_R:SIDE R",
    "0:0,1:0,2:0,3:0,4:0,5:0,6:0,7:0",
    "#AD4E94,#3C83AB,#616BAA,#3C83AB,#3C83AB,#616BAA,#3C83AB,#AD4E94",
    8,8,58,56,96,4,true,"soft","lane_strobe",true,false,"segmented"},
  GamePreset{"iidx","beatmania IIDX-style · 7 keys + scratch (map keys)",
    "q:SCR−,a:SCR+,s:1,d:2,f:3,space:4,j:5,k:6,l:7",
    "0:0,0:1,1:1,2:0,3:1,4:0,5:1,6:0,7:1",
    "#9A434A,#9A434A,#68798E,#355DAB,#68798E,#355DAB,#68798E,#355DAB,#68798E",
    9,8,58,48,36,4,true,"solid","punch",false,false,"smear"},
  GamePreset{"popn","pop'n music-style · 9 buttons (map keys)",
    "z:1,s:2,x:3,d:4,c:5,f:6,v:7,g:8,b:9",
    "0:1,1:0,2:1,3:0,4:1,5:0,6:1,7:0,8:1",
    "#68798E,#A17C19,#3B8C51,#336CB4,#B94345,#336CB4,#3B8C51,#A17C19,#68798E",
    9,9,52,52,0,4,true,"capsule","wobble",false,true,"solid"}
};
inline const GamePreset* find_game_preset(std::string_view id){
  for(const auto& p:game_presets)if(id==p.id)return &p;
  return nullptr;
}
}
