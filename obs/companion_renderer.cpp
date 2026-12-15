#include "companion_renderer.hpp"
#include "companion_animation.hpp"
#include "draw_helpers.hpp"
#include "artwork_theme.hpp"
#include "taiko_painter.hpp"
namespace jkps {
static void ellipse(cairo_t* c,double x,double y,double rx,double ry,uint32_t color,double alpha=1){
  cairo_save(c);cairo_translate(c,x,y);cairo_scale(c,rx,ry);
  cairo_new_sub_path(c);cairo_arc(c,0,0,1,0,6.283185307);rgba(c,color,alpha);cairo_fill(c);cairo_restore(c);
}
static uint32_t deck_color(const CompanionInput& in){
  if(in.finish==ControllerFinish::pearl)return 0xffb9c6d5;
  if(in.finish==ControllerFinish::neon)return 0xff352039;
  return in.deck=="arcade"?0xff4c3e33:0xff3b3540;
}
static void paint_keycap(cairo_t* c,const CompanionRect& r,const CompanionLane& lane,double p,
                         const std::string& deck,bool labels,const std::string& font){
    const double dip=p*std::min(4.,r.h*.12);
    const double top=r.y+dip,hh=std::max(1.,r.h-4-dip);
    const auto base=mix_color(0xff55505c,lane.color|0xff000000u,p);
    if(deck=="drums"){
      double radius=std::min(r.w,hh)*.47;
      ellipse(c,r.x+r.w/2,top+hh/2,radius,radius,0xff211f27);
      const double cx=r.x+r.w/2,cy=top+hh/2;
      ellipse(c,cx,cy,std::max(1.,radius-2),std::max(1.,radius-2),mix_color(base,0xffc3b9c8,.35));
      ellipse(c,cx,cy,std::max(1.,radius*.79),std::max(1.,radius*.79),base);
      if(radius>9){
        ellipse(c,cx,cy-radius*.22,radius*.55,radius*.16,0xffffffff,.11);
        for(int i=0;i<4;++i){
          const double angle=i*1.57079632679+.78539816339;
          ellipse(c,cx+std::cos(angle)*radius*.88,cy+std::sin(angle)*radius*.88,1.25,1.25,0xffd4c9d4,.8);
        }
      }
    }else{
      double radius=deck=="guitar"?std::min(r.w,hh)*.4:deck=="arcade"?std::min(14.,hh*.32):std::min(8.,hh*.22);
      rgba(c,0xff191820);rounded(c,r.x,r.y+3,r.w,r.h-3,radius);cairo_fill(c);
      rgba(c,base);rounded(c,r.x,top,r.w,hh,radius);cairo_fill(c);
      rgba(c,mix_color(base,0xffffffff,.20),.8);rounded(c,r.x+2,top+2,std::max(1.,r.w-4),std::max(1.,hh*.15),radius*.4);cairo_fill(c);
    }
    if(labels&&r.w>=12&&hh>=10){
      cairo_save(c);cairo_rectangle(c,r.x,top,r.w,hh);cairo_clip(c);
      text(c,lane.label,r.x+1,top+std::max(0.,(hh-12)*.5),int(r.w)-2,std::clamp(int(hh*.40),8,15),contrast_ink(base),true,font);
      cairo_restore(c);
    }

}
namespace {
struct DeckSurfaceDelete {void operator()(cairo_surface_t* p)const{if(p)cairo_surface_destroy(p);}};
struct DeckContextDelete {void operator()(cairo_t* p)const{if(p)cairo_destroy(p);}};
struct DeckFontDelete {void operator()(cairo_font_options_t* p)const{if(p)cairo_font_options_destroy(p);}};
struct DeckBox {int x=0,y=0,w=0,h=0;bool valid=false;};
bool overlaps(DeckBox a,DeckBox b){
  return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;
}
}
struct CompanionDeckCache::State {
  int width=0,height=0;
  bool labels=false;
  std::string deck,font;
  AimHand hand=AimHand::Off;
  int cols=0,rows=0;
  std::vector<Slot> slots;
  std::vector<std::string> names;
  std::vector<DeckBox> boxes;
  std::unique_ptr<cairo_surface_t,DeckSurfaceDelete> surface;
  std::unique_ptr<cairo_font_options_t,DeckFontDelete> options;
  cairo_antialias_t antialias=CAIRO_ANTIALIAS_DEFAULT;
  double tolerance=0;
  PangoFontMap* map=nullptr;
  guint serial=0;
  ~State(){if(map)g_object_unref(map);}
};
CompanionDeckCache::CompanionDeckCache()=default;
CompanionDeckCache::~CompanionDeckCache()=default;
bool CompanionDeckCache::prepare(cairo_t* c,const CompanionInput& in,const std::vector<CompanionRect>& rects,
                                 bool labels,const std::string& font,int width,int height){
  // Only the fully opaque deck interior is cacheable. Guitar's custom
  // potentially translucent colors and arbitrary external CTMs stay direct.
  if(in.deck=="guitar"||in.finish!=ControllerFinish::classic||in.aim.hand!=AimHand::Off||width<180||height<160||width>720||height>640||
     rects.size()>32||in.lanes.size()>32){state.reset();return false;}
  if(cairo_get_operator(c)!=CAIRO_OPERATOR_OVER)return false;
  cairo_matrix_t m;cairo_get_matrix(c,&m);
  const double sx=width/360.,sy=height/320.;
  double dx,dy,dsx,dsy;
  auto* target=cairo_get_target(c);
  cairo_surface_get_device_offset(target,&dx,&dy);
  cairo_surface_get_device_scale(target,&dsx,&dsy);
  if(m.xx!=sx||m.yy!=sy||m.xy!=0||m.yx!=0||m.x0!=0||m.y0!=0||dx!=0||dy!=0||dsx!=1||dsy!=1||
     cairo_surface_get_type(target)!=CAIRO_SURFACE_TYPE_IMAGE||cairo_image_surface_get_format(target)!=CAIRO_FORMAT_ARGB32||
     cairo_image_surface_get_width(target)!=width||cairo_image_surface_get_height(target)!=height)return false;
  double clip_x,clip_y,clip_right,clip_bottom;
  cairo_clip_extents(c,&clip_x,&clip_y,&clip_right,&clip_bottom);
  if(clip_x>0||clip_y>0||clip_right<360||clip_bottom<320||!cairo_in_clip(c,180,250))return false;
  // Native painters have a full rectangular clip; other contexts bypass.
  auto* clip=cairo_copy_clip_rectangle_list(c);
  const bool full=clip&&clip->status==CAIRO_STATUS_SUCCESS&&clip->num_rectangles==1&&
    clip->rectangles[0].x<=0&&clip->rectangles[0].y<=0&&
    clip->rectangles[0].x+clip->rectangles[0].width>=360&&clip->rectangles[0].y+clip->rectangles[0].height>=320;
  if(clip)cairo_rectangle_list_destroy(clip);
  if(!full)return false;
  std::unique_ptr<cairo_font_options_t,DeckFontDelete> options(cairo_font_options_create());
  cairo_get_font_options(c,options.get());
  auto* map=pango_cairo_font_map_get_default();const auto serial=pango_font_map_get_serial(map);
  const auto aa=cairo_get_antialias(c);const auto tolerance=cairo_get_tolerance(c);
  const size_t count=std::min(rects.size(),in.lanes.size());
  if(state&&state->width==width&&state->height==height&&state->labels==labels&&state->deck==in.deck&&
     state->font==font&&state->hand==in.aim.hand&&state->cols==in.layout.cols&&state->rows==in.layout.rows&&
     state->slots==in.layout.slots&&state->names.size()==count&&
     std::equal(state->names.begin(),state->names.end(),in.lanes.begin(),[](const auto& name,const auto& lane){return name==lane.label;})&&
     state->map==map&&state->serial==serial&&state->antialias==aa&&state->tolerance==tolerance&&
     cairo_font_options_equal(state->options.get(),options.get()))return bool(state->surface);
  auto next=std::make_unique<State>();
  next->width=width;next->height=height;next->labels=labels;next->deck=in.deck;next->font=font;
  next->hand=in.aim.hand;next->cols=in.layout.cols;next->rows=in.layout.rows;next->slots=in.layout.slots;
  next->options=std::move(options);next->antialias=aa;next->tolerance=tolerance;
  next->map=static_cast<PangoFontMap*>(g_object_ref(map));next->serial=serial;
  // A box must be at least one device pixel inside the opaque rounded
  // deck. Reject any tile sharing device pixels with another key.
  auto inside=[](double x,double y){
    const double cx=std::clamp(x,23.,337.),cy=std::clamp(y,214.,287.);
    return (x-cx)*(x-cx)+(y-cy)*(y-cy)<13.*13.;
  };
  for(size_t i=0;i<count;++i){
    next->names.push_back(in.lanes[i].label);
    const auto& r=rects[i];const int x=int(std::floor(r.x*sx)),y=int(std::floor(r.y*sy));
    const int right=int(std::ceil((r.x+r.w)*sx)),bottom=int(std::ceil((r.y+r.h)*sy));
    DeckBox box{x,y,right-x,bottom-y,false};
    box.valid=box.w>0&&box.h>0&&inside((x-1)/sx,(y-1)/sy)&&inside((right+1)/sx,(y-1)/sy)&&
      inside((x-1)/sx,(bottom+1)/sy)&&inside((right+1)/sx,(bottom+1)/sy);
    next->boxes.push_back(box);
  }
  for(size_t i=0;i<count;++i)for(size_t j=i+1;j<count;++j)
    if(overlaps(next->boxes[i],next->boxes[j]))next->boxes[i].valid=next->boxes[j].valid=false;
  if(std::none_of(next->boxes.begin(),next->boxes.end(),[](auto box){return box.valid;})){state=std::move(next);return false;}
  next->surface.reset(cairo_image_surface_create(CAIRO_FORMAT_ARGB32,width,height));
  if(cairo_surface_status(next->surface.get())!=CAIRO_STATUS_SUCCESS)return false;
  std::unique_ptr<cairo_t,DeckContextDelete> ctx(cairo_create(next->surface.get()));
  cairo_set_font_options(ctx.get(),next->options.get());cairo_set_antialias(ctx.get(),aa);cairo_set_tolerance(ctx.get(),tolerance);
  cairo_scale(ctx.get(),sx,sy);
  rgba(ctx.get(),in.deck=="arcade"?0xff4c3e33:0xff3b3540);cairo_paint(ctx.get());
  for(size_t i=0;i<count;++i)if(next->boxes[i].valid)paint_keycap(ctx.get(),rects[i],in.lanes[i],0,in.deck,labels,font);
  if(cairo_status(ctx.get())!=CAIRO_STATUS_SUCCESS)return false;
  ctx.reset();cairo_surface_flush(next->surface.get());
  state=std::move(next);++build_count;return true;
}
bool CompanionDeckCache::draw(cairo_t* c,size_t i){
  if(!state||!state->surface||i>=state->boxes.size()||!state->boxes[i].valid)return false;
  const auto r=state->boxes[i];
  cairo_save(c);cairo_identity_matrix(c);cairo_new_path(c);cairo_rectangle(c,r.x,r.y,r.w,r.h);cairo_clip(c);
  cairo_set_operator(c,CAIRO_OPERATOR_SOURCE);cairo_set_source_surface(c,state->surface.get(),0,0);cairo_paint(c);
  cairo_restore(c);++hit_count;return true;
}
void render_companion(cairo_t* c,const Character& character,const CompanionInput& in,Time now,Time since,
                      bool labels,bool sleep,const std::string& font,int width,int height,bool unavailable,CompanionDeckCache* deck_cache){
  const auto pose=companion_pose(in,now,since<0?now:since,sleep);
  const auto rects=controller_rects(in);
  const bool taiko=taiko_prop(in);
  const auto rotary=rotary_pose(in,now);
  auto rotary_rect=[&](const RotaryPose& r){
    const auto a=rects[size_t(r.negative)],b=rects[size_t(r.positive)];
    const double x=std::min(a.x,b.x),y=std::min(a.y,b.y);
    return CompanionRect{x,y,std::max(a.x+a.w,b.x+b.w)-x,std::max(a.y+a.h,b.y+b.h)-y};
  };
  auto dial_radius=[](CompanionRect r){return std::min(r.w,r.h)*.43;};

  const auto species=character.species;
  const uint32_t coat=character.coat,eye=character.eyes;
  const uint32_t shadow=mix_color(coat,0xff15131a,.42),light=mix_color(coat,0xffe4dbed,.15);
  const double coat_level=(.2126*(coat&255)+.7152*((coat>>8)&255)+.0722*((coat>>16)&255))/255.;
  // Dark coats need a readable contour on dark stream backgrounds too.
  const uint32_t edge=mix_color(mix_color(coat,0xff101017,.55),0xffd5cbdc,
    .36*std::clamp((.42-coat_level)/.30,0.,1.)),pink=character.accent;
  const auto cream=mix_color(coat,0xfff7f3ed,.78);
  const auto body=character.body?character.body:coat;
  const auto ear_color=character.ear?character.ear:pink;
  const auto paw_color=character.paw?character.paw:coat;
  const auto paw_light=character.paw?mix_color(paw_color,0xffe4dbed,.15):light;
  const auto tail_color=character.tail?character.tail:coat;
  const auto marking_color=mix_color(coat,contrast_ink(coat),.32);
  const auto reaction=in.reaction.active(now)?in.reaction.kind:ReactionKind::none;
  const bool resting=reaction==ReactionKind::rest;
  const bool happy=reaction==ReactionKind::milestone||reaction==ReactionKind::results;
  const bool startled=reaction==ReactionKind::miss||reaction==ReactionKind::slider_break;
  const double pulse=reaction==ReactionKind::none||reaction==ReactionKind::rest?0:
    std::max(0.,1.-double(now-in.reaction.started)/std::max<int64_t>(1,in.reaction.until-in.reaction.started));
  const auto motion=character_motion(species,pose,in.reaction,now,since<0?now:since);
  const double lean=pose.lean*9.,body_y=motion.bob+(pose.sleep?17.:pose.energy*-3.-pose.expression*3.+(startled?5:happy?-9:0)*pulse+(resting?5*(1-pose.energy):0));
  const double tail_phase=motion.tail_sway;
  cairo_save(c);cairo_scale(c,width/360.,height/320.);
  // All character art is original procedural Cairo geometry. No upstream assets.
  // Species silhouettes use the same paw rig; never read external assets.
  if(species==Species::cat){
    auto tail=[&](double width,uint32_t col){
      rgba(c,col);cairo_set_line_width(c,width);cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);
      cairo_move_to(c,226,187+body_y);
      cairo_curve_to(c,287,203+body_y,310,139+body_y,282+tail_phase*9,118+body_y);cairo_stroke(c);
    };
    tail(20*character.tail_size,edge);tail(14*character.tail_size,tail_color);
  }else if(species==Species::fox||species==Species::axolotl){
    const bool fox=species==Species::fox;
    cairo_save(c);cairo_translate(c,226,181+body_y);
    cairo_scale(c,character.tail_size,character.tail_size);
    const double tip=tail_phase*7;
    auto silhouette=[&]{
      cairo_move_to(c,-8,9);
      if(fox){
        cairo_curve_to(c,34,22,87,6,86,-34);
        cairo_curve_to(c,84,-58,65+tip,-70,53+tip,-76);
        cairo_curve_to(c,65+tip,-49,35,-32,23,-10);
      }else{
        cairo_curve_to(c,26,19,77,12,89,-18);
        cairo_curve_to(c,91,-39,85+tip,-55,92+tip,-62);
        cairo_curve_to(c,76+tip,-53,62,-27,42,-18);
        cairo_curve_to(c,24,-11,13,-6,4,-7);
      }
      cairo_close_path(c);
    };
    silhouette();rgba(c,edge);cairo_set_line_width(c,5);cairo_set_line_join(c,CAIRO_LINE_JOIN_ROUND);cairo_stroke_preserve(c);
    rgba(c,tail_color);cairo_fill_preserve(c);cairo_clip(c);
    if(fox){
      rgba(c,cream);cairo_move_to(c,42+tip,-72);cairo_line_to(c,104,-81);cairo_line_to(c,104,-37);
      cairo_curve_to(c,77,-46,65,-30,46,-44);cairo_close_path(c);cairo_fill(c);
    }else{
      rgba(c,ear_color,.75);cairo_move_to(c,2,6);
      cairo_curve_to(c,60,7,81,-11,85+tip,-54);cairo_curve_to(c,82,-21,52,-23,28,-12);
      cairo_close_path(c);cairo_fill(c);
      rgba(c,light,.7);cairo_set_line_width(c,2.2);cairo_move_to(c,19,3);
      cairo_curve_to(c,63,-1,78,-17,80+tip,-42);cairo_stroke(c);
    }
    cairo_restore(c);
  }else if(species==Species::rabbit){
    ellipse(c,245,182+body_y+motion.tail_sway*3,19*character.tail_size,19*character.tail_size,edge);ellipse(c,245,182+body_y+motion.tail_sway*3,16*character.tail_size,16*character.tail_size,character.tail?tail_color:cream);
  }else if(species==Species::bear){
    ellipse(c,245,185+body_y,12*character.tail_size,13*character.tail_size,edge);ellipse(c,245,184+body_y,9*character.tail_size,10*character.tail_size,tail_color);
  }
  if(species==Species::robot){
    const double w=116*character.body_width;
    rgba(c,edge);rounded(c,180-w/2,145+body_y,w,76,19);cairo_fill(c);
    rgba(c,body);rounded(c,184-w/2,149+body_y,w-8,68,16);cairo_fill(c);
    rgba(c,character.belly?character.belly:shadow);rounded(c,156,176+body_y,48,18,5);cairo_fill(c);
    for(int i=0;i<3;++i)ellipse(c,169+i*11,185+body_y,2.4,2.4,i==1?eye:pink,i==1?1.-.45*motion.breath:1.);
  }else{
    ellipse(c,180,171+body_y,66*character.body_width,51,edge);
    ellipse(c,180,169+body_y,63*character.body_width,48,body);
    ellipse(c,180,180+body_y,42*character.body_width*(1+(species==Species::frog?.06*motion.breath:0)),32,character.belly?character.belly:(species==Species::fox||species==Species::rabbit?cream:light),.70);
  }
  cairo_save(c);cairo_translate(c,lean,body_y);
  cairo_translate(c,180,0);cairo_scale(c,character.head_width,1);cairo_translate(c,-180,0);
  auto ear=[&](double x,int sign){
    cairo_save(c);cairo_translate(c,x,88);cairo_rotate(c,sign*motion.ear_sway);cairo_translate(c,0,-88);cairo_scale(c,sign,1);
    rgba(c,edge);cairo_move_to(c,-27,101);cairo_line_to(c,-25,40);
    cairo_curve_to(c,-24,31,-16,30,-10,35);
    cairo_line_to(c,34,82);cairo_close_path(c);cairo_fill(c);
    rgba(c,coat);cairo_move_to(c,-23,96);cairo_line_to(c,-22,43);
    cairo_curve_to(c,-20,35,-15,35,-11,40);
    cairo_line_to(c,28,82);cairo_close_path(c);cairo_fill(c);
    rgba(c,ear_color,.65);cairo_move_to(c,-16,48);cairo_line_to(c,15,80);
    cairo_line_to(c,-18,82);cairo_close_path(c);cairo_fill(c);
    cairo_restore(c);
  };
  if(species==Species::cat||species==Species::fox){
    cairo_save(c);cairo_translate(c,180,95);cairo_scale(c,1,character.ear_size*(species==Species::fox?1.18:1));cairo_translate(c,-180,-95);
    ear(126,1);ear(234,-1);cairo_restore(c);
  }else if(species==Species::rabbit){
    for(int side:{-1,1}){
      cairo_save(c);cairo_translate(c,180+side*32,65);cairo_rotate(c,side*.20+side*motion.ear_sway);
      ellipse(c,0,0,19,46*character.ear_size,edge);
      ellipse(c,0,0,16,43*character.ear_size,coat);
      ellipse(c,0,-3,8,32*character.ear_size,ear_color,.85);cairo_restore(c);
    }
  }else if(species==Species::bear){
    for(int side:{-1,1}){
      const double x=180+side*(57+motion.ear_sway*30),y=66+motion.ear_sway*12;
      ellipse(c,x,y,25*character.ear_size,25*character.ear_size,edge);
      ellipse(c,x,y,21*character.ear_size,21*character.ear_size,coat);
      ellipse(c,x,y,12*character.ear_size,12*character.ear_size,character.ear?ear_color:cream,.70);
    }
  }else if(species==Species::frog){
    for(int side:{-1,1}){
      ellipse(c,180+side*40,68,29,31,edge);
      ellipse(c,180+side*40,68,26,28,coat);
    }
  }else if(species==Species::axolotl){
    for(int side:{-1,1})for(int i=0;i<3;++i){
      double x=180+side*(i==0?55:i==1?64:63),y=75+i*22;
      cairo_save(c);cairo_translate(c,x,y);cairo_rotate(c,side*((i-1)*.38+motion.ear_sway*(1+i*.15)));
      const double length=45*character.ear_size;
      auto gill=[&](double width,uint32_t col){
        rgba(c,col);cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);cairo_set_line_width(c,width);
        cairo_move_to(c,0,0);cairo_curve_to(c,side*length*.4,1,side*length*.8,-4,side*length,-8);cairo_stroke(c);
      };
      gill(10,edge);gill(7,ear_color);
      for(int k=1;k<=4;++k){
        const double gx=side*length*k/5.,gy=-8.*k/5.;
        for(int direction:{-1,1}){
          cairo_move_to(c,gx,gy);cairo_line_to(c,gx+side*4,gy+direction*(7-k*.65));
          rgba(c,ear_color);cairo_set_line_width(c,3.5);cairo_stroke(c);
        }
      }
      cairo_restore(c);
    }
  }else if(species==Species::robot){
    for(int side:{-1,1}){
      rgba(c,edge);rounded(c,180+side*75-12,91,24,39,6);cairo_fill(c);
      rgba(c,pink);rounded(c,180+side*75-9,96,18,29,4);cairo_fill(c);
    }
  }
  if(species==Species::robot){
    rgba(c,edge);rounded(c,103,48,154,123,24);cairo_fill(c);
    rgba(c,coat);rounded(c,107,52,146,115,21);cairo_fill(c);
    rgba(c,0xff2e3037);rounded(c,119,75,122,68,15);cairo_fill(c);
  }else{
    ellipse(c,180,110,species==Species::frog?81:75,species==Species::frog?53:62,edge);
    ellipse(c,180,109,species==Species::frog?78:72,species==Species::frog?50:59,coat);
  }
  if(species==Species::fox){
    ellipse(c,150,137,38,23,cream);ellipse(c,210,137,38,23,cream);
  }else if(species==Species::bear||species==Species::rabbit){
    ellipse(c,180,137,32,25,cream);
  }
  // Markings are contained in the head rather than floating outside the silhouette.
  cairo_save(c);
  if(species==Species::robot){rounded(c,107,52,146,115,21);cairo_clip(c);}
  else{cairo_save(c);cairo_translate(c,180,109);cairo_scale(c,species==Species::frog?78:72,species==Species::frog?50:59);cairo_arc(c,0,0,1,0,6.283185307);cairo_restore(c);cairo_clip(c);}
  if(character.marking==Marking::blaze){
    rgba(c,cream,.86);cairo_move_to(c,163,45);cairo_curve_to(c,190,66,165,90,195,105);
    cairo_curve_to(c,211,74,194,55,196,44);cairo_close_path(c);cairo_fill(c);
  }else if(character.marking==Marking::spots){
    for(auto pt:std::array<std::array<double,3>,5>{{{130,81,7},{143,65,4},{216,75,9},{228,90,4},{180,62,5}}})
      ellipse(c,pt[0],pt[1],pt[2],pt[2]*.80,marking_color,.65);
  }else if(character.marking==Marking::stripes){
    rgba(c,marking_color,.72);cairo_set_line_width(c,7);cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);
    for(int i=-1;i<=1;++i){cairo_move_to(c,180+i*20,49);cairo_line_to(c,180+i*13,77+5*(i==0));}
    cairo_stroke(c);
  }cairo_restore(c);
  if(species!=Species::robot)ellipse(c,155,78,32,14,light,.11);
  else{rgba(c,light,.32);rounded(c,121,56,72,3,1.5);cairo_fill(c);}
  double open=std::clamp((1-pose.blink)*(1-pose.expression*.24+(startled?.25:happy?-.22:0)*pulse-(resting?.2*(1-pose.energy):0)),.08,1.);
  const double gaze=pose.lean*5.;
  const double ey=species==Species::frog?80.:109.;
  const double eye_offset=species==Species::frog?40.:29.;
  for(double ex:{180-eye_offset,180+eye_offset}){
    if(pose.expression>.01&&open>=.18){
      rgba(c,edge,.75*pose.expression);cairo_set_line_width(c,2.8);cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);
      const double direction=ex<180?1:-1;
      cairo_move_to(c,ex-direction*12,ey-24);cairo_line_to(c,ex+direction*10,ey-21+4*pose.expression);cairo_stroke(c);
    }
    if(open<.18){
      rgba(c,eye);cairo_set_line_width(c,3);cairo_move_to(c,ex-12,ey+3);
      cairo_curve_to(c,ex-7,ey+9,ex+7,ey+9,ex+12,ey+3);cairo_stroke(c);
    }else{
      if(species==Species::robot){
        rgba(c,eye);rounded(c,ex-13+gaze*.4,ey-15*open,26,30*open,5);cairo_fill(c);
        rgba(c,eye,.20);rounded(c,ex-17,ey-19*open,34,38*open,7);cairo_fill(c);
      }else{
        ellipse(c,ex,ey,16,20*open,edge);
        ellipse(c,ex,ey,14,18*open,eye);
        ellipse(c,ex+gaze,ey+1,(species==Species::cat?5:8)+pose.energy*3,13*open,0xff15121b);
        ellipse(c,ex+gaze+3,ey-7,3.2,3.2*open,0xffffffff,.9);
      }
    }
  }
  auto expressive_mouth=[&](double y,uint32_t ink,bool screen=false){
    const double amount=motion.mouth_amount;
    if(motion.mouth==MouthShape::neutral)return false;
    const auto shape=motion.mouth;
    const auto inner=species==Species::cat?shadow:ink;
    if(screen){
      rgba(c,ink);
      if(shape==MouthShape::surprise){rounded(c,176-amount*3,y-2,8+amount*6,6+amount*5,3);cairo_fill(c);}
      else if(shape==MouthShape::smile){
        cairo_set_line_width(c,3);cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);
        cairo_move_to(c,165,y-3);cairo_line_to(c,172,y+4*amount);cairo_line_to(c,188,y+4*amount);cairo_line_to(c,195,y-3);cairo_stroke(c);
      }else{rounded(c,shape==MouthShape::sleep?174:166,y,shape==MouthShape::sleep?12:28,3,1.5);cairo_fill(c);}
    }else if(shape==MouthShape::surprise||shape==MouthShape::sleep){
      const double rx=shape==MouthShape::sleep?3.5:5+3*amount,ry=shape==MouthShape::sleep?2+amount:4+5*amount;
      if(species==Species::cat)ellipse(c,180,y+3,rx+1,ry+1,ink);
      ellipse(c,180,y+3,rx,ry,inner);
      if(shape==MouthShape::surprise)ellipse(c,180,y+5+amount,2.5+amount,1.5+amount,pink,.8);
    }else if(shape==MouthShape::smile){
      rgba(c,inner);cairo_move_to(c,164,y-3);cairo_curve_to(c,174,y+3,186,y+3,196,y-3);
      cairo_curve_to(c,190,y+10*amount+3,170,y+10*amount+3,164,y-3);cairo_close_path(c);
      if(species==Species::cat){cairo_fill_preserve(c);rgba(c,ink);cairo_set_line_width(c,1.3);cairo_stroke(c);}else cairo_fill(c);
      ellipse(c,180,y+4+amount*2,5,2.2,pink,.75);
    }else{
      rgba(c,ink);cairo_set_line_width(c,2.4);cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);
      const double w=shape==MouthShape::focus?7:12;
      cairo_move_to(c,180-w,y);cairo_curve_to(c,176,y+2,184,y+2,180+w,y);cairo_stroke(c);
    }
    return true;
  };
  if(species==Species::frog||species==Species::axolotl){
    ellipse(c,140,123,10,5,pink,.46+pose.expression*.3);ellipse(c,220,123,10,5,pink,.46+pose.expression*.3);
    rgba(c,edge);cairo_set_line_width(c,3);
    if(!expressive_mouth(130,edge)){cairo_move_to(c,162,127);cairo_curve_to(c,170,144,190,144,198,127);cairo_stroke(c);}
    if(species==Species::frog){
      ellipse(c,171,115,2,1.6,edge);ellipse(c,189,115,2,1.6,edge);
    }
  }else if(species==Species::robot){
    if(!expressive_mouth(130,eye,true)){rgba(c,eye);rounded(c,161,130,38,4,2);cairo_fill(c);}
    for(double x:{129.,231.})ellipse(c,x,150,3,3,pink);
  }else{
    ellipse(c,140,133,12,5,pink,.24+pose.expression*.45);ellipse(c,220,133,12,5,pink,.24+pose.expression*.45);
    rgba(c,species==Species::bear||species==Species::fox?edge:pink);
    cairo_move_to(c,174,131);cairo_curve_to(c,178,128,182,128,186,131);
    cairo_line_to(c,180,136);cairo_close_path(c);cairo_fill(c);
    if(!expressive_mouth(141,species==Species::cat?light:edge)){
    rgba(c,species==Species::cat?light:edge);cairo_set_line_width(c,2.4);cairo_move_to(c,180,136);
    cairo_curve_to(c,178,143,170,144,166,139);
    cairo_move_to(c,180,136);cairo_curve_to(c,182,143,190,144,194,139);cairo_stroke(c);
    if(species==Species::rabbit){
      rgba(c,0xfffafafa);rounded(c,176,140,8,7,2);cairo_fill(c);
      rgba(c,edge,.5);cairo_set_line_width(c,1);cairo_move_to(c,180,141);cairo_line_to(c,180,146);cairo_stroke(c);
    }
    }
    if(species==Species::cat||species==Species::fox||species==Species::rabbit){
      rgba(c,species==Species::cat?light:edge,.72);cairo_set_line_width(c,1.5);
      for(int i=0;i<3;++i){
        cairo_move_to(c,132,133+i*4);cairo_line_to(c,104,126+i*9);
        cairo_move_to(c,228,133+i*4);cairo_line_to(c,256,126+i*9);
      }cairo_stroke(c);
    }
  }
  cairo_save(c);
  cairo_translate(c,180+character.accessory_x,85+character.accessory_y);
  cairo_rotate(c,character.accessory_rotation*3.141592653589793/180);
  cairo_scale(c,character.accessory_scale,character.accessory_scale);
  cairo_translate(c,-180,-85);
  if(character.accessory==Accessory::bow){
    double x=223,y=68;
    rgba(c,pink);cairo_move_to(c,x,y);cairo_line_to(c,x-22,y-13);
    cairo_curve_to(c,x-30,y-13,x-30,y+13,x-22,y+13);cairo_line_to(c,x,y);
    cairo_line_to(c,x+22,y-13);cairo_curve_to(c,x+30,y-13,x+30,y+13,x+22,y+13);
    cairo_close_path(c);cairo_fill(c);ellipse(c,x,y,7,8,edge);ellipse(c,x,y,5,6,pink);
  }else if(character.accessory==Accessory::headphones){
    rgba(c,edge);cairo_set_line_width(c,10);cairo_arc(c,180,106,78,3.36,6.06);cairo_stroke(c);
    rgba(c,pink);cairo_set_line_width(c,5);cairo_arc(c,180,106,78,3.36,6.06);cairo_stroke(c);
    for(double x:{103.,257.}){rgba(c,edge);rounded(c,x-11,96,22,41,8);cairo_fill(c);
      rgba(c,pink);rounded(c,x-8,100,16,33,6);cairo_fill(c);}
  }else if(character.accessory==Accessory::antenna){
    rgba(c,edge);cairo_set_line_width(c,5);cairo_move_to(c,180,53);cairo_line_to(c,180+motion.ear_sway*80,29);cairo_stroke(c);
    ellipse(c,180+motion.ear_sway*80,26,8,8,edge);ellipse(c,180+motion.ear_sway*80,26,5.5,5.5,eye);
  }
  cairo_restore(c);cairo_restore(c);
  // A miniature controller uses the exact logical input layout (including spans).
  if(taiko){
    // Low-profile drum body and the same four-sector surface as the
    // native Overlay. No separate keycaps or opaque rectangular deck.
    ellipse(c,taiko_cx,305,53,7,0xff27242b,.6);
    ellipse(c,taiko_cx,taiko_cy+7,taiko_radius,taiko_radius,0xff39302c);
    ellipse(c,taiko_cx,taiko_cy+5,taiko_radius-2,taiko_radius-2,
      in.finish==ControllerFinish::classic?0xff4a76ad:deck_color(in));
    std::array<uint32_t,4> colors{};
    std::array<double,4> strengths{};
    for(size_t i=0;i<4;++i){
      const auto& lane=in.lanes[i];
      const auto attack=taiko_strike_attack(in,i,now);
      colors[i]=lane.color;strengths[i]=lane.down?1.:attack;
    }
    paint_split_taiko(c,taiko_cx,taiko_cy,taiko_radius,colors,strengths,
      in.finish==ControllerFinish::classic?0xffc6c4bb:in.finish==ControllerFinish::pearl?0xffe1d7cb:0xff8f7591);
    // Independent impact marks for all four lanes, including chords
    // on the same side (one stick per paw, not four artificial arms).
    for(size_t i=0;i<4;++i){
      const auto attack=taiko_strike_attack(in,i,now);
      if(attack>.06){
        rgba(c,0xffffffff,attack*.9);cairo_set_line_width(c,1.5);
        cairo_arc(c,taiko_targets[i],taiko_cy,3+3*(1-attack),0,6.283185307);cairo_stroke(c);
      }
    }
    if(labels){
      text(c,"KAT / DON",12,282,105,10,0xffd6cdd0,true,font);
      text(c,"DON / KAT",243,282,105,10,0xffd6cdd0,true,font);
    }
  }else if(guitar_prop(in)){
    // Horizontal toy instrument: headstock, fretboard, sculpted body,
    // bridge, strings and a separate pair of observed strum controls.
    cairo_save(c);
    rgba(c,0xff191820);rounded(c,9,229,215,47,7);cairo_fill(c);
    rgba(c,0xff6d5140);rounded(c,11,231,215,43,6);cairo_fill(c);
    rgba(c,0xffb08b69);rounded(c,13,234,211,34,4);cairo_fill(c);
    cairo_new_path(c);cairo_move_to(c,195,234);
    cairo_curve_to(c,220,232,214,203,247,204);
    cairo_curve_to(c,262,205,265,215,282,210);
    cairo_curve_to(c,324,195,349,215,349,254);
    cairo_curve_to(c,350,294,322,307,284,301);
    cairo_curve_to(c,265,297,255,287,239,299);
    cairo_curve_to(c,220,309,202,286,205,270);
    cairo_line_to(c,195,270);cairo_close_path(c);
    rgba(c,0xff191820);cairo_fill_preserve(c);
    rgba(c,mix_color(in.accent,shadow,.28));cairo_set_line_width(c,2.5);cairo_stroke_preserve(c);
    rgba(c,in.finish==ControllerFinish::classic?mix_color(in.accent,shadow,.58):deck_color(in));cairo_fill(c);
    // Pickguard and bridge.
    rgba(c,0xffd6cdd0,.65);rounded(c,224,218,55,56,12);cairo_fill(c);
    rgba(c,0xff312b35);rounded(c,216,235,9,34,3);cairo_fill(c);
    for(int i=0;i<4;++i){
      rgba(c,0xffe9d7bd,.48);cairo_set_line_width(c,.8);
      cairo_move_to(c,15,241+i*7);cairo_line_to(c,221,241+i*7);cairo_stroke(c);
    }
    for(double y:{239.,265.})ellipse(c,19,y,4,4,0xffe2ccd0);
    ellipse(c,321,252,9,9,0xff28232b);ellipse(c,321,252,5,5,0xffd5c9d0);
    cairo_restore(c);
  }else if(in.deck=="guitar"){
    rgba(c,shadow);rounded(c,12,203,336,99,29);cairo_fill(c);
    rgba(c,in.finish==ControllerFinish::classic?mix_color(in.accent,shadow,.67):deck_color(in));rounded(c,17,205,326,91,26);cairo_fill(c);
  }else{
    rgba(c,0xff191820);rounded(c,8,201,344,105,15);cairo_fill(c);
    rgba(c,deck_color(in));rounded(c,10,201,340,99,13);cairo_fill(c);
    if(in.deck=="arcade"){
      for(double sx:{16.,344.})ellipse(c,sx,301,2,2,0xffaaa4a0);
    }
  }
  if(in.finish==ControllerFinish::neon&&!guitar_prop(in)&&!taiko){
    rgba(c,in.accent,.78);rounded(c,11,202,338,97,12);cairo_set_line_width(c,1.5);cairo_stroke(c);
  }
  if(in.aim.hand!=AimHand::Off){
    const double x=in.aim.hand==AimHand::Left?14:182;
    const auto& aim=in.aim.hand==AimHand::Left?pose.left:pose.right;
    rgba(c,0xff25232c);rounded(c,x,206,164,92,8);cairo_fill(c);
    rgba(c,0xff827c91,.35);rounded(c,x+5,211,154,82,5);cairo_set_line_width(c,1);cairo_stroke(c);
    for(int i=1;i<4;++i){
      rgba(c,0xff827c91,.14);cairo_move_to(c,x+5+i*154./4,211);cairo_line_to(c,x+5+i*154./4,293);cairo_stroke(c);
    }
    if(aim.aiming){
      const double px=x+12+aim.x*140,py=218+aim.y*68;
      ellipse(c,px,py,5+aim.press*7,5+aim.press*7,in.accent,.25+aim.press*.55);
      ellipse(c,px,py,2.5,2.5,in.accent);
    }else if(labels)text(c,in.aim.device==AimDevice::Mouse?
      (in.pointer.ready?"Mouse idle":"Mouse unavailable"):(in.pointer.ready?"Pen out of range":"Tablet unavailable"),
      x+8,246,148,11,0xffc4bacc,false,font);
  }
  const bool has_rotary=std::any_of(rotary.begin(),rotary.end(),[](const auto& r){return r.lane>=0;});
  const bool cache_ready=!taiko&&!has_rotary&&deck_cache&&deck_cache->prepare(c,in,rects,labels,font,width,height);
  for(size_t i=0;!taiko&&i<rects.size()&&i<in.lanes.size();++i){
    if(std::any_of(rotary.begin(),rotary.end(),[&](const auto& r){return r.lane>=0&&(int(i)==r.negative||int(i)==r.positive);}))continue;
    const auto& lane=in.lanes[i];
    const double age=lane.pressed<0?1.:std::clamp(double(now-lane.pressed)/240.,0.,1.);
    const double p=lane.down?1.:(1-age)*(1-age);
    if(!(p==0&&cache_ready&&deck_cache->draw(c,i)))paint_keycap(c,rects[i],lane,p,in.deck,labels,font);
    if(in.analog&&i<in.axes.size()&&in.axes[i].valid()&&rects[i].w>=8&&rects[i].h>=10){
      const auto& r=rects[i];const auto magnitude=axis_magnitude(in.axes[i]);
      const double w=r.w-4,y=r.y+r.h-4;
      rgba(c,0xff17151c);rounded(c,r.x+2,y,w,3,1);cairo_fill(c);
      if(magnitude>0){rgba(c,lane.color);rounded(c,r.x+2,y,w*magnitude,3,1);cairo_fill(c);}
    }
  }
  for(const auto& r:rotary)if(r.lane>=0){
    const auto box=rotary_rect(r);
    const double x=box.x+box.w*.5,y=box.y+box.h*.5,radius=dial_radius(box);
    const auto accent=in.lanes[size_t(r.lane)].color;
    rgba(c,in.finish==ControllerFinish::pearl?0xffa0aebc:0xff27242d);rounded(c,box.x,box.y,box.w,box.h,5);cairo_fill(c);
    ellipse(c,x,y,radius,radius,0xff17151c);
    ellipse(c,x,y,radius*.93,radius*.93,r.direction?mix_color(0xff77727e,accent,.45):0xff77727e);
    ellipse(c,x,y,radius*.82,radius*.82,0xff35313c);
    if(r.scratch){
      for(double scale:{.72,.61,.49}){
        rgba(c,0xffaaa3b3,.28);cairo_set_line_width(c,.8);
        cairo_arc(c,x,y,radius*scale,0,6.283185307);cairo_stroke(c);
      }
      ellipse(c,x,y,radius*.26,radius*.26,accent,.65);
    }else{
      for(int n=0;n<12;++n){
        const double angle=n*6.283185307/12+r.angle;
        rgba(c,0xffbcb6c4,.55);cairo_set_line_width(c,1.2);
        cairo_move_to(c,x+std::cos(angle)*radius*.67,y+std::sin(angle)*radius*.67);
        cairo_line_to(c,x+std::cos(angle)*radius*.79,y+std::sin(angle)*radius*.79);cairo_stroke(c);
      }
    }
    const double angle=r.angle-1.57079632679;
    rgba(c,r.direction?accent:0xffc9c2ce);cairo_set_line_width(c,std::max(1.5,radius*.13));
    cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);
    cairo_move_to(c,x+std::cos(angle)*radius*.32,y+std::sin(angle)*radius*.32);
    cairo_line_to(c,x+std::cos(angle)*radius*.72,y+std::sin(angle)*radius*.72);cairo_stroke(c);
    if(r.direction){
      rgba(c,accent,.85);cairo_set_line_width(c,2);
      cairo_arc(c,x,y,radius*.96,r.direction<0?2.8:5.9,r.direction<0?4.4:7.5);cairo_stroke(c);
    }
    if(r.encoder&&radius>=10){
      ellipse(c,x,y+radius*.53,2,2,0xfff5d79b);
      if(labels&&box.w>=radius*2+42)text(c,"REL",box.x+2,box.y+1,28,8,0xffe2dce6,true,font);
    }
    if(r.measured&&radius>=10){
      ellipse(c,x,y+radius*.53,2,2,0xffc3e8da);
      if(labels&&box.w>=radius*2+42)text(c,"AXIS",box.x+2,box.y+1,28,8,0xffe2dce6,true,font);
    }
    if(labels&&box.w>=radius*2+42){
      text(c,"−",box.x+3,y-7,14,11,0xffe2dce6,true,font);
      text(c,"+",box.x+box.w-16,y-7,14,11,0xffe2dce6,true,font);
    }
  }
  auto paw=[&](CompanionPaw p,int side){
    double px=180+side*45,py=196;
    const auto& fingers=side<0?pose.left_fingers:pose.right_fingers;
    const bool detailed=in.fingers&&(in.aim.hand==AimHand::Off||
      (side<0?in.aim.hand!=AimHand::Left:in.aim.hand!=AimHand::Right));
    if(detailed){
      double sx=0,sy=0,weight=0;
      for(const auto& f:fingers)if(f.lane>=0&&size_t(f.lane)<rects.size()){
        const auto r=rects[size_t(f.lane)];sx+=(r.x+r.w*.5)*f.press;sy+=(r.y+r.h*.32)*f.press;weight+=f.press;
      }
      if(weight>0){const double reach=.4+.6*std::min(1.,weight);px+=(sx/weight-px)*reach;py+=(sy/weight-py)*reach;}
    }else if(p.aiming){
      const double x=side<0?14:182;
      px=x+12+p.x*140;py=218+p.y*68-p.press*3;
    }else if(p.lane>=0&&size_t(p.lane)<rects.size()){
      auto r=rects[size_t(p.lane)];double reach=.40+.60*p.press;
      px+=(r.x+r.w*.5-px)*reach;
      py+=(r.y+r.h*.32-py)*reach;
    }
    const auto gesture=controller_gesture(in,p,now,side);
    const bool has_target=p.lane>=0&&size_t(p.lane)<rects.size();
    double tx=px,ty=py;
    if(has_target){
      const auto& target=rects[size_t(p.lane)];
      tx=target.x+target.w*.5;ty=target.y+target.h*.40;
    }
    const auto& dial=rotary[side<0?0:1];
    const bool turning=dial.direction&&p.lane==dial.lane;
    TaikoStick drumstick{};
    if(taiko){
      drumstick=taiko_hand_stick(in,side,now);
      px=drumstick.grip_x;py=drumstick.grip_y;
    }else if(turning){
      const auto box=rotary_rect(dial);
      const double radius=dial_radius(box),angle=dial.angle-1.57079632679;
      tx=box.x+box.w*.5+std::cos(angle)*radius*.72;
      ty=box.y+box.h*.5+std::sin(angle)*radius*.72;
      px=tx;py=ty-10;
    }else if(gesture.kind==ControllerGestureKind::stick){
      // Lift after the actual press, even if the input remains held.
      // Idle sticks remain visible without adding another clock or state.
      if(has_target){
        px=std::lerp(px,tx-side*14.,.78);
        py=std::lerp(py,ty-22.-16.*(1-gesture.attack),.85);
      }else{px=180+side*47;py=190;}
      const double tip_x=has_target?tx:px+side*24;
      const double tip_y=has_target?ty-20*(1-gesture.attack):py+24;
      rgba(c,edge);cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);cairo_set_line_width(c,6);
      cairo_move_to(c,px-side*9,py-12);cairo_line_to(c,tip_x,tip_y);cairo_stroke(c);
      rgba(c,0xffa9d5e7);cairo_set_line_width(c,3.2);
      cairo_move_to(c,px-side*9,py-12);cairo_line_to(c,tip_x,tip_y);cairo_stroke(c);
      if(has_target&&gesture.attack>.06){
        rgba(c,in.lanes[size_t(p.lane)].color,gesture.attack*.8);cairo_set_line_width(c,2);
        cairo_arc(c,tx,ty,6+12*(1-gesture.attack),0,6.283185307);cairo_stroke(c);
      }
    }else if(gesture.kind==ControllerGestureKind::strum&&has_target){
      px=tx+12;py=ty+gesture.direction*(4+12*gesture.attack)-8;
    }else if(gesture.kind==ControllerGestureKind::button&&has_target){
      px=std::lerp(px,tx,.75);py=std::lerp(py,ty-14,.75);
    }
    const double shoulder=180+side*43;
    rgba(c,edge);cairo_set_line_width(c,23*character.paw_size);cairo_move_to(c,shoulder,173+body_y);
    cairo_curve_to(c,shoulder+side*9,191,px,py-13,px,py);cairo_stroke(c);
    rgba(c,paw_color);cairo_set_line_width(c,18*character.paw_size);cairo_move_to(c,shoulder,173+body_y);
    cairo_curve_to(c,shoulder+side*9,191,px,py-13,px,py);cairo_stroke(c);
    if(species==Species::robot){
      ellipse(c,shoulder,173+body_y,9*character.paw_size,9*character.paw_size,edge);
      ellipse(c,shoulder,173+body_y,5*character.paw_size,5*character.paw_size,pink);
      const double w=28*character.paw_size,h=18*character.paw_size;
      rgba(c,edge);rounded(c,px-w/2,py-h/2,w,h,4);cairo_fill(c);
      rgba(c,paw_light);rounded(c,px-w/2+2,py-h/2+2,w-4,h-4,3);cairo_fill(c);
      for(int j=-1;j<=1;++j)ellipse(c,px+j*5,py+1,1.3,2,shadow,.8);
    }else{
      ellipse(c,px,py,15*character.paw_size,10*character.paw_size,edge);ellipse(c,px,py-1,13*character.paw_size,9*character.paw_size,paw_light);
      for(int j=-1;j<=1;++j)ellipse(c,px+j*5,py+1,1.5,2.2,shadow,.7);
    }
    if(taiko){
      // Paint after the arm so the stick is visibly gripped and the
      // contact end reaches the selected drum region at attack=1.
      cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);
      rgba(c,edge);cairo_set_line_width(c,6);
      cairo_move_to(c,px+side*9,py-8);cairo_line_to(c,drumstick.tip_x,drumstick.tip_y);cairo_stroke(c);
      rgba(c,0xffa9d5e7);cairo_set_line_width(c,3.2);
      cairo_move_to(c,px+side*9,py-8);cairo_line_to(c,drumstick.tip_x,drumstick.tip_y);cairo_stroke(c);
      ellipse(c,px,py,6*character.paw_size,4*character.paw_size,paw_light);
    }else if(detailed){
      for(size_t i=0;i<fingers.size();++i){
        const auto& f=fingers[i];
        double root=px+(double(i)-1.5)*6*character.paw_size;
        double fx=root,fy=py+8*character.paw_size;
        if(f.lane>=0&&size_t(f.lane)<rects.size()){
          const auto r=rects[size_t(f.lane)];const double reach=.4+.6*f.press;
          fx+=(r.x+r.w*.5-fx)*reach;fy+=(r.y+r.h*.42-fy)*reach;
        }
        rgba(c,edge);cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);cairo_set_line_width(c,9*character.paw_size);
        cairo_move_to(c,root,py);cairo_line_to(c,fx,fy);cairo_stroke(c);
        rgba(c,paw_light);cairo_set_line_width(c,6*character.paw_size);
        cairo_move_to(c,root,py);cairo_line_to(c,fx,fy);cairo_stroke(c);
        if(f.lane>=0&&size_t(f.lane)<in.lanes.size())
          ellipse(c,fx,fy,3.5*character.paw_size,3.5*character.paw_size,in.lanes[size_t(f.lane)].color,.35+.65*f.press);
      }
    }else if(p.aiming&&in.aim.device==AimDevice::Mouse){
      // The mouse is a binary click visualization, not analog pressure.
      rgba(c,0xff191820);rounded(c,px-9,py-16,18,24,7);cairo_fill(c);
      rgba(c,mix_color(0xff69636f,in.accent,p.press));rounded(c,px-7,py-14,14,20,6);cairo_fill(c);
      rgba(c,0xff27232c);cairo_set_line_width(c,1.5);cairo_move_to(c,px,py-13);cairo_line_to(c,px,py-5);cairo_stroke(c);
    }else if(p.aiming){
      // A small stylus extends from the paw to the tablet contact.
      rgba(c,0xff17151d);cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);cairo_set_line_width(c,5);
      cairo_move_to(c,px-9,py-18);cairo_line_to(c,px+2,py+p.press*3);cairo_stroke(c);
      rgba(c,in.accent,.85);cairo_set_line_width(c,2);cairo_move_to(c,px-9,py-18);cairo_line_to(c,px,py-2);cairo_stroke(c);
    }else if(gesture.kind==ControllerGestureKind::strum&&has_target){
      // A small pick follows the observed up/down strum direction.
      rgba(c,edge);cairo_move_to(c,px-8,py-2);cairo_line_to(c,px+2,py+2);
      cairo_line_to(c,px-11,py+gesture.direction*10);cairo_close_path(c);cairo_fill(c);
      rgba(c,in.lanes[size_t(p.lane)].color,.65+.35*gesture.attack);
      cairo_move_to(c,px-7,py);cairo_line_to(c,px-1,py+2);
      cairo_line_to(c,px-10,py+gesture.direction*7);cairo_close_path(c);cairo_fill(c);
    }else if(turning){
      ellipse(c,tx,ty,5,5,edge);ellipse(c,tx,ty,3.5,3.5,paw_light);
    }else if(gesture.kind==ControllerGestureKind::button&&has_target&&!(dial.lane>=0&&(p.lane==dial.negative||p.lane==dial.positive))){
      rgba(c,edge);cairo_set_line_cap(c,CAIRO_LINE_CAP_ROUND);cairo_set_line_width(c,10*character.paw_size);
      cairo_move_to(c,px,py);cairo_line_to(c,tx,ty);cairo_stroke(c);
      rgba(c,paw_light);cairo_set_line_width(c,7*character.paw_size);
      cairo_move_to(c,px,py);cairo_line_to(c,tx,ty);cairo_stroke(c);
      ellipse(c,tx,ty,4,4,in.lanes[size_t(p.lane)].color,.4+.6*gesture.attack);
    }else if(gesture.kind!=ControllerGestureKind::stick&&p.lane>=0&&p.press>.15&&size_t(p.lane)<in.lanes.size()){
      rgba(c,in.lanes[size_t(p.lane)].color,.75*p.press);cairo_set_line_width(c,2);
      cairo_arc(c,px,py,17+5*(1-p.press),3.5,5.9);cairo_stroke(c);
    }
  };
  paw(pose.left,-1);paw(pose.right,1);
  if(pose.held>2)text(c,std::to_string(pose.held)+" held",256,171,86,12,in.accent,true,font);
  if(reaction!=ReactionKind::none){
    const auto color=happy?0xff9bdcb0:startled?0xffe4a1a8:0xffbbbed9;
    std::string message;
    switch(reaction){
      case ReactionKind::milestone:message=std::to_string(in.reaction.value)+" combo";break;
      case ReactionKind::miss:message="Miss";break;
      case ReactionKind::slider_break:message="Slider break";break;
      case ReactionKind::rest:message="Break time";break;
      case ReactionKind::results:message="Results";break;
      default:break;
    }
    rgba(c,0xef24212b);rounded(c,240,12,114,27,9);cairo_fill(c);
    rgba(c,color);rounded(c,240,12,114,27,9);cairo_set_line_width(c,1.5);cairo_stroke(c);
    text(c,message,243,19,108,12,color,true,font);
    if(happy||startled){
      for(int i=0;i<3;++i){
        const double x=72+i*12,y=49-12*pulse-i*5;
        ellipse(c,x,y,2.5+pulse*2,2.5+pulse*2,color,.4+.6*pulse);
      }
    }
  }
  if(pose.sleep)text(c,"z Z",260,58,65,18,0xffd4c8dc,true,font);
  if(unavailable)text(c,"Linked overlay unavailable",20,305,320,10,0xffe0d6e7,false,font);
  cairo_restore(c);
}
}
