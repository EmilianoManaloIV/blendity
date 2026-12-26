#include "tests/test_common.h"
#include "probe_revision.h"
#include "src/scene/ac123/api.h"
#include "src/scene/ac123/save.h"
#include "src/scene/blockout_object.h"
#include "src/editor/vg124/integration.h"
#include <thread>
#include <iostream>
#include <fstream>
#include <chrono>
namespace v=bl::vg124;
using namespace bl;
using namespace std;
static void require_ok(bool ok,const char *why){if(!ok){cerr<<why<<endl;exit(3);}}
static bool exists_file(const string& name){return ifstream(name).good();}
static void put(string name,int n){
 string t=name+".tmp";ofstream(t)<<n<<endl;
 for(int i=0;i<500;i++){if(exists_file(name))remove(name.c_str());if(rename(t.c_str(),name.c_str())==0)return;this_thread::sleep_for(chrono::milliseconds(10));}
 require_ok(rename(t.c_str(),name.c_str())==0,"marker failure");
}
static void mansion(Editor&ed,bool mixed){
 auto&s=ed.scene();ed.select_for_test(0,false);s.clear();
 while(s.next_id()<10){auto*x=s.create("skip");s.destroy(x);}
 auto*a=s.create("Mansion");auto*b=s.create("Annex");
 require_ok(a->id==10&&b->id==11,"owner IDs");
 auto piece=[&](GameObject*g,float x,float y,float z,float X,float Y,float Z){
  auto*t=s.create("Structure",g);t->set_local_position({(x+X)/2,(y+Y)/2,(z+Z)/2});
  t->add<BlockoutPiece>()->size={X-x,Y-y,Z-z};
 };
 for(auto*g:{a,b}){
  g->add<Blockout>()->cell=.125f;g->add<MeshFilter>()->mesh=make_shared<Mesh>();g->add<MeshRenderer>();
 }
 // 1009 mansion.json, measured surfaces in metres.
 piece(a,0,-0.25,0,12.5,0,4);
piece(a,0,4,0,12.5,4.25,4);
piece(a,-0.25,0,0,0,4,4);
piece(a,12.5,0,0,12.75,4,4);
piece(a,0,0,-0.25,12.5,4,0);
piece(a,0,0,4,12.5,4,4.25);
piece(a,4,0,0,4.25,4,1);
piece(a,4,0,3,4.25,4,4);
piece(a,4,3,1,4.25,4,3);
piece(a,8.25,0,0,8.5,4,4);
piece(b,16,-0.25,0,20,0,4);
piece(b,16,4,0,20,4.25,4);
piece(b,15.75,0,0,16,4,4);
piece(b,20,0,0,20.25,4,4);
piece(b,16,0,-0.25,20,2,0);
piece(b,16,3,-0.25,20,4,0);
piece(b,16,2,-0.25,17,3,0);
piece(b,19,2,-0.25,20,3,0);
piece(b,16,0,4,20,4,4.25);
 for(auto*g:{a,b}){
  ed.select_for_test(g->id,false);for(int f=0;f<3;f++)ed.step_frame_headless();
  ed.command("blockout wait");ed.command("blockout bake");ed.step_frame_headless();
  require_ok(g->get<BlockoutBaked>()!=nullptr,"bake");
  const auto*m=g->evaluated_mesh();require_ok(m&&!m->positions.empty(),"empty");
  ac123::FitInput in;in.positions=m->positions;in.corner_verts=m->corner_verts;in.face_offsets=m->face_offsets;
  ac123::Compound cc;cc.owner=g->id;cc.source=ac123::geometry_source(in);
  for(int i=(g==a?1:4);i<=(g==a?3:4);i++){
   ac123::Part p;p.id=i;p.center={i==4?18.f:2.f+(i-1)*4.25f,2,2};p.size=Vec3(4);p.trigger=true;cc.high_water=i;cc.parts.push_back(p);
   v::Member mem;mem.id=i;mem.shape=v::Shape::TriggerPart;mem.part=i;mem.owner=g->id;mem.source_revision=cc.source;
   if(!mixed){mem.shape=v::Shape::Box;mem.part=0;mem.local=Mat4::translate(p.center);mem.half_extents=Vec3(2);mem.source_revision=0;}s.volume_groups.members.push_back(mem);
  }
  if(mixed)require_ok(ac123::encode_compound(cc,g->add<CompoundColliderComponent>()->data),"trigger encoding");
 }
 v::Group quiet;quiet.id=100;quiet.label="Quiet Rooms";quiet.members={1,3,4};quiet.blend_distance=1;
 v::Group alarm;alarm.id=101;alarm.label="Alarm";alarm.members={2};alarm.blend_distance=1;
 if(mixed){auto other=s.volume_groups.members.front();other.id=5;s.volume_groups.members.push_back(other);alarm.members.push_back(5);}
 v::Profile profile;profile.id=42;profile.label="Alarm";profile.key="alarm";profile.purpose="trigger";
 alarm.profile_keys={"42"};s.volume_profiles.profiles.push_back(profile);
 s.volume_groups.groups={quiet,alarm};s.volume_groups.revision=1;
 require_ok(v::valid_model(s.volume_groups),"invalid model");
 ed.volume_commit("Prepared test mansion");ed.step_frame_headless();
 v::editor_state(ed).overlay=true;
}
static void edited(Editor& ed,string kind){
 auto&s=ed.scene();auto&vol=s.volume_groups;
 bool fest=kind=="festival";
 for(int j=0;j<(fest?3:1);j++){
  v::Group g;g.id=300+j;g.label=j==2?"Stage":"Floor";g.priority=j==2?10:0;
  if(fest){
   v::Profile p;p.id=g.id;p.label=g.label;p.key="lobby.audio";p.fields["gain"]=.25*(j+1);p.purpose="audio";
   s.volume_profiles.profiles.push_back(p);g.profile_keys.push_back(to_string(p.id));
  }
  vol.groups.push_back(g);
 }
 auto add=[&](uint64_t owner,uint64_t part,uint64_t source,int index){
  v::Member m;m.id=vol.members.size()+1;m.owner=owner;m.part=part;m.shape=v::Shape::TriggerPart;m.source_revision=source;
  vol.members.push_back(m);vol.groups[index].members.push_back(m.id);
 };
 if(kind=="northlight"){
  for(auto&g:s.objects())if(auto*c=g->get<CompoundColliderComponent>()){
   if(!c->enabled||c->data.compare(0,4,"cc2 ")!=0)continue;ac123::Compound cc;require_ok(ac123::decode_compound(c->data,g->id,cc),"decode");
   for(auto&p:cc.parts)if(p.trigger)add(g->id,p.id,cc.source,0);
  }
  require_ok(vol.members.size()==41,"sensor count");cout<<"north sensors "<<vol.members.size()<<endl;
 }else{
  while(s.next_id()<9001){auto*g=s.create("skip");s.destroy(g);}
  Vec3 pos[]={{0,1,0},{10,1,0},{0,7,0},{1,1,0}};
  for(int i=0;i<(fest?4:2);i++){
   auto*g=s.create("Sensor");require_ok(g->id==9001+i,"sensor ID");g->set_local_position(pos[i]);
   auto m=primitives::cube(.01f);g->add<MeshFilter>()->mesh=m;g->add<MeshRenderer>();
   ac123::FitInput in;in.positions=m->positions;in.corner_verts=m->corner_verts;in.face_offsets=m->face_offsets;
   ac123::Compound cc;cc.owner=g->id;cc.source=ac123::geometry_source(in);
   ac123::Part p;p.id=1;p.trigger=true;p.size=i==3?Vec3(1,2,1):Vec3(4,2,4);cc.parts.push_back(p);
   if(!fest){p.id=2;p.center={0,0,10};cc.parts.push_back(p);}
   cc.high_water=p.id;
   require_ok(ac123::encode_compound(cc,g->add<CompoundColliderComponent>()->data),"sensor");
   add(g->id,1,cc.source,i<2?0:i-1);
  }
 }
 vol.revision=1;require_ok(v::valid_model(vol),"edited model");ed.volume_commit("Edited");
}

int main(int argc,char**argv){
 if(argc<4)return 1;
 register_builtin_components();research::register_features();Log::echo_stdout=false;
 string kind=argv[1],dir=string(argv[2])+"/";bool mixed=kind=="mixed";
 ofstream(dir+"probe-revision.txt") << PROBE_REVISION << endl;
 Editor ed;ed.init_headless(1100,800);ed.viewport_device_for_test(1);ed.set_render_cache_verify(false);
 if(mixed||kind=="mansion")mansion(ed,mixed);
 else{
  require_ok(exists_file(dir+"input.scene"),"missing scene");
  ed.command("open "+dir+"input.scene");ed.command("blockout wait");ed.step_frame_headless();
 }
 auto &s=ed.scene();string original=save_scene_text(s);if(mixed||kind=="mansion"){ofstream file(dir+"baked.scene",ios::binary);file<<original;require_ok(file.good(),"fixture");}
 ed.command("save "+dir+"source.scene");
 require_ok(exists_file(dir+"source.scene"),"save scratch source");
 require_ok(ed.livelink_start(0),"start");
 auto*l=ed.livelink_for_test();l->set_interval_for_test(0);put(dir+"port.txt",l->port());
 auto pump=[&](){ed.step_frame_headless();this_thread::sleep_for(chrono::milliseconds(50));};
 auto until=[&](auto ready){auto limit=chrono::steady_clock::now()+chrono::minutes(7);while(!ready()){require_ok(chrono::steady_clock::now()<limit,"timeout");pump();}};
 until([&]{return l->clients()>=argc-3;});
 for(int tick=1;tick<=(mixed?6:kind=="mansion"?1:2);++tick){
  auto&vol=s.volume_groups;
  if(tick==2&&!mixed)edited(ed,kind);
  else if(tick==2)v::editor_state(ed).overlay=false;
  if(tick==3)vol.groups[0].enabled=false;
  if(tick==4){vol.groups[0].enabled=true;vol.members[4].enabled=false;}
  if(tick==5){vol.members[4].enabled=true;vol.groups[0].members.pop_back();vol.members.erase(vol.members.begin()+3);s.destroy(s.find(11));}
  if(tick==6){string error;require_ok(load_scene_text(original,s,error),"restore");}
  if(tick>2)vol.revision=tick;
  for(int n=0;n<20;n++)pump();
  cout<<kind<<" "<<tick<<" peers "<<l->clients()<<" groups "<<vol.groups.size()<<endl;
  put(dir+"tick.txt",tick);
  until([&]{ for(int n=3;n<argc;n++)if(!exists_file(dir+argv[n]+"-"+to_string(tick)+".ok"))return false;return true;});
 }
 put(dir+"done.txt",1);
}
