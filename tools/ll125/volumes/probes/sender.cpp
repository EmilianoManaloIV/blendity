// SPDX-License-Identifier: GPL-2.0-or-later
#include "src/scene/colliders.h"
#include "tests/test_common.h"
#include "probe_revision.h"
#include "src/scene/ac123/api.h"
#include "src/scene/ac123/save.h"
#include "src/scene/blockout_object.h"
#include "src/editor/vg124/integration.h"
// BEGIN volume_marker
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace volume_marker {
enum class Result { success, transient, failed };

template<class Attempt>
bool retry_replace(Attempt attempt) {
    for (int i = 0; i < 50; ++i) {
        if (i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const Result result = attempt();
        if (result != Result::transient) return result == Result::success;
    }
    return false;
}

// One sender per fresh case directory. Keep the old tick readable until commit.
inline bool publish(const std::string& name, int value) {
    const std::string temp = name + ".tmp";
    std::ofstream out(temp);
    out << value << '\n';
    out.close();
    if (!out) return false;
#ifdef _WIN32
    return retry_replace([&] {
        if (MoveFileExA(temp.c_str(), name.c_str(), MOVEFILE_REPLACE_EXISTING))
            return Result::success;
        const DWORD error = GetLastError();
        if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION ||
            error == ERROR_ACCESS_DENIED) return Result::transient;
        return Result::failed;
    });
#else
    return std::rename(temp.c_str(), name.c_str()) == 0;
#endif
}
} // namespace volume_marker
// END volume_marker

#include <iostream>
namespace v=bl::vg124;
using namespace bl;
using namespace std;
static void require_ok(bool ok,const char *why){if(!ok){cerr<<why<<endl;exit(3);}}
static bool exists_file(const string& name){return ifstream(name).good();}
static void put(const string& name,int n){
 if(!volume_marker::publish(name,n)){
  cerr<<"marker failure "<<name<<" value "<<n<<endl;
  exit(3);
 }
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

static GameObject *owner_at(Editor &ed,uint64_t id,const char *name,Vec3 position){
 auto &s=ed.scene();
 while(s.next_id()<id){auto *skip=s.create("skip");s.destroy(skip);}
 auto *g=s.create(name);
 require_ok(g->id==id,"fixture owner");
 g->set_local_position(position);
 g->add<MeshFilter>()->mesh=primitives::cube(2.f);
 g->add<MeshRenderer>();
 return g;
}

static uint64_t geometry(const Mesh &mesh){
 ac123::FitInput input;
 input.positions=mesh.positions;
 input.corner_verts=mesh.corner_verts;
 input.face_offsets=mesh.face_offsets;
 return ac123::geometry_source(input);
}

// Fit each disconnected brick separately. Whole-wall simplification can
// merge adjacent rows and would no longer exercise a 66-part snapshot.
static void wall(Editor &ed,bool refresh){
 auto *g=refresh?ed.scene().find(10):owner_at(ed,10,"Wall66",{});
 require_ok(g!=nullptr,"wall owner");
 auto mesh=make_shared<Mesh>();
 ac123::Compound cc;
 cc.owner=10;cc.limit=66;
 for(int i=0;i<66;i++){
  // Retain the reference input's winding and vertex order for geometry_source.
  Mesh brick;
  const float x=float(i%11-5)-(refresh&&i%11==0?.25f:0.f);
  const float y=float(i/11)+.5f;
  const auto offset=uint32_t(mesh->positions.size());
  for(float z:{-.125f,.125f}){
   brick.add_vert({x-.375f,y-.375f,z});
   brick.add_vert({x+.375f,y-.375f,z});
   brick.add_vert({x+.375f,y+.375f,z});
   brick.add_vert({x-.375f,y+.375f,z});
  }
  for(auto point:brick.positions)mesh->add_vert(point);
  constexpr uint32_t faces[][4]={{0,3,2,1},{4,5,6,7},{0,1,5,4},{1,2,6,5},{2,3,7,6},{3,0,4,7}};
  for(auto &f:faces)mesh->add_face({offset+f[0],offset+f[1],offset+f[2],offset+f[3]});
  ColliderComponent box;
  fit_collider(box,brick);
  require_ok(box.size.x==.75f&&box.size.y==.75f&&box.size.z==.25f,"brick dimensions");
  ac123::Part part;
  part.id=++cc.high_water;part.center=box.center;part.size=box.size;
  cc.parts.push_back(part);
 }
 g->get<MeshFilter>()->mesh=mesh;
 cc.source=geometry(*mesh);
 require_ok(cc.source==(refresh?7881721945798892143ull:13908540345111435887ull),"wall geometry");
 auto *component=refresh?g->get<CompoundColliderComponent>():g->add<CompoundColliderComponent>();
 require_ok(component&&ac123::encode_compound(cc,component->data),"wall bake");
}

static v::Profile profile(uint64_t id,const string &key,const string &purpose){
 v::Profile p;
 p.id=id;p.label=p.key=key;p.purpose=purpose;
 return p;
}

static v::Profile hall(double exposure){
 auto p=profile(42,"hall","post_processing");
 p.fields["exposure"]=exposure;
 return p;
}

static void commit_fixture(Editor &ed,int tick){
 auto &model=ed.scene().volume_groups;
 model.revision=tick;
 require_ok(v::valid_model(model),"fixture model");
 ed.volume_commit("Supplemental volume fixture");
}

static void gallery(Editor &ed){
 mansion(ed,true);
 auto &s=ed.scene();
 auto &model=s.volume_groups;
 model.members.pop_back();
 model.groups[1].members.pop_back();
 for(auto &m:model.members)m.label=string(1,char('A'+m.id-1));
 model.groups[0].label="Gallery";
 model.groups[0].profile_keys={"42"};
 model.groups[1].profile_keys={"43"};
 s.volume_profiles.profiles={hall(2),profile(43,"alarm","trigger")};
 commit_fixture(ed,1);
}

static void sites(Editor &ed){
 ed.select_for_test(0,false);
 auto &s=ed.scene();
 s.clear();
 auto *sensor=owner_at(ed,20,"Trigger",{0,1,0});
 ac123::Compound cc;
 cc.owner=20;cc.high_water=1;cc.source=geometry(*sensor->get<MeshFilter>()->mesh);
 ac123::Part p;
 p.id=1;p.size=Vec3(2);p.trigger=true;
 cc.parts.push_back(p);
 require_ok(ac123::encode_compound(cc,sensor->add<CompoundColliderComponent>()->data),"site trigger");
 v::Member m;
 m.id=1;m.owner=20;m.shape=v::Shape::TriggerPart;m.part=1;m.source_revision=cc.source;
 v::Group group;
 group.id=200;group.label="Crossing";group.members={1};group.profile_keys={"43"};
 s.volume_groups.members={m};
 s.volume_groups.groups={group};
 s.volume_profiles.profiles={profile(43,"alarm","trigger")};
 for(int i=1;i<=2;i++){
  auto *g=owner_at(ed,20+i,i==1?"Primitive":"Mesh",{5.f*i,1,0});
  auto *c=g->add<ColliderComponent>();
  c->fit=false;c->size=Vec3(2);c->shape=i==1?0:int(ColliderShape::Mesh);
 }
 commit_fixture(ed,2);
}

static void effects(Editor &ed){
 auto &s=ed.scene();
 v::Group room,pool;
 room.id=100;room.label="Gallery";room.members={31};room.profile_keys={"42","44","45"};
 pool.id=102;pool.label="Pool";pool.members={32,33};pool.profile_keys={"46"};
 s.volume_groups.groups={room,pool};
 for(int i=31;i<=33;i++){
  auto *g=owner_at(ed,i,"Room",{i==31?0.f:i==32?10.f:13.f,1,0});
  v::Member m;
  m.id=m.owner=g->id;m.half_extents=Vec3(2);
  s.volume_groups.members.push_back(m);
 }
 auto rain=profile(44,"rain","environment"),nav=profile(45,"blocked","navigation"),water=profile(46,"pool","water");
 rain.fields["fog_density"]=.1;nav.fields["exclude"]=true;water.fields["surface"]=2.;
 s.volume_profiles.profiles={hall(2),rain,nav,water};
 commit_fixture(ed,1);
}

static void advance(Editor &ed,const string &kind,int tick){
 auto &s=ed.scene();
 if(kind=="wall"&&tick==3)wall(ed,true);
 if(kind=="effects"&&tick==2){
  s.volume_profiles.profiles.front()=hall(3);
  commit_fixture(ed,tick);
 }
 if(kind!="controls"||tick<2)return;
 if(tick==2)sites(ed);
 bool disabled=tick==6||tick==7;
 s.find(20)->get<CompoundColliderComponent>()->triggers_enabled=!disabled&&tick!=3;
 s.find(21)->get<ColliderComponent>()->enabled=!disabled&&tick!=4;
 s.find(22)->get<ColliderComponent>()->enabled=!disabled&&tick!=5;
}

static string token(const string &path){
 ifstream file(path);
 string value,extra;
 require_ok(bool(file>>value)&&!(file>>extra)&&value.size()==32,"invalid session token");
 return value;
}

int main(int argc,char**argv){
 if(argc<4)return 1;
 register_builtin_components();research::register_features();Log::echo_stdout=false;
 string kind=argv[1],dir=string(argv[2])+"/";bool mixed=kind=="mixed";
 ofstream(dir+"probe-revision.txt") << PROBE_REVISION << endl;
 Editor ed;ed.init_headless(1100,800);ed.viewport_device_for_test(1);ed.set_render_cache_verify(false);
 bool extra=kind=="controls"||kind=="legacy"||kind=="wall"||kind=="effects";
 if(extra)ed.scene().clear();
 if(kind=="controls")gallery(ed);
 else if(kind=="legacy")sites(ed);
 else if(kind=="wall")wall(ed,false);
 else if(kind=="effects")effects(ed);
 else if(mixed||kind=="mansion")mansion(ed,mixed);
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
 if(extra){
  require_ok(argc==7,"four receivers required");
  const int last=kind=="controls"?8:kind=="wall"?3:kind=="effects"?2:1;
  const int restart=kind=="controls"?7:kind=="wall"?2:0;
  string session=token(dir+"session.txt");
  ofstream journal(dir+"sessions.jsonl");
  auto record=[&](int tick,const char *event){
   auto net=l->net_stats();
   journal<<"{\"tick\":"<<tick<<",\"event\":\""<<event<<"\",\"session\":\""<<session
          <<"\",\"port\":"<<l->port()<<",\"clients\":"<<l->clients()<<",\"accepted\":"<<net.accepted
          <<",\"bytes\":"<<net.bytes<<",\"volumePeers\":"<<l->stats().volume_peers<<"}"<<endl;
   require_ok(journal.good(),"session journal");
  };
  // Server counters survive stop/start on this Link.
  uint64_t accepted=4,bytes_before=0;
  auto check_peers=[&](){
   require_ok(l->clients()==4&&l->net_stats().accepted==accepted,"lost or replaced receiver");
  };
  auto barrier=[&](string suffix,bool online){
   until([&]{
    if(online)check_peers();
    for(int i=3;i<argc;i++){
     auto path=dir+argv[i]+suffix;
     if(!exists_file(path))return false;
     require_ok(token(path)==session,"stale acknowledgement");
    }
    return true;
   });
  };
  for(int tick=1;tick<=last;tick++){
   string suffix="-"+to_string(tick)+".ok";
   if(tick==restart){
    for(int i=3;i<argc;i++)require_ok(!exists_file(dir+argv[i]+".closed"),"early close");
    const auto old_port=l->port();
    ed.livelink_stop();
    require_ok(!l->running()&&l->clients()==0,"stop");
    record(tick,"stopped");
    bytes_before=l->net_stats().bytes;
    accepted+=4;
    barrier(".closed",false);
    string next=token(dir+"reconnect.txt");
    require_ok(next!=session,"reused session");
    session=next;
    require_ok(ed.livelink_start(0),"restart");
    l=ed.livelink_for_test();
    l->set_interval_for_test(0);
    require_ok(l->port()!=old_port,"reused listener port");
    put(dir+"port2.txt",l->port());
    until([&]{return l->clients()>=4;});
   }
   check_peers();
   advance(ed,kind,tick);
   for(int i=0;i<20;i++)pump();
   until([&]{
    check_peers();
    return l->stats().volume_peers==(kind=="legacy"?0:4)&&l->net_stats().bytes>bytes_before;
   });
   ofstream snapshot(dir+"source-"+to_string(tick)+".scene",ios::binary);
   snapshot<<save_scene_text(s);
   snapshot.close();
   require_ok(snapshot.good(),"source snapshot");
   for(int i=3;i<argc;i++)require_ok(!exists_file(dir+argv[i]+suffix),"early receipt");
   record(tick,"ready");
   put(dir+"tick.txt",tick);
   barrier(suffix,true);
   record(tick,"ack");
  }
  put(dir+"done.txt",1);
  return 0;
 }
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
