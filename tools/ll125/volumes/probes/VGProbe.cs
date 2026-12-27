// SPDX-License-Identifier: GPL-2.0-or-later
using UnityEditor.SceneManagement;
using System.Text;
using System;
using System.Linq;
using System.IO;
using System.Reflection;
using System.Collections.Generic;
using UnityEngine;
using UnityEditor;
using Blendity.LiveLink;
using System.Net.Sockets;
using G=Blendity.LiveLink.BlendityVolumeGroup;

public static class VGProbe {
 // The editor client intentionally suspends during Play. Feed the joined
 // parser and applier over a dedicated loopback connection for physics.
 static class L {
  static TcpClient socket;
  static LiveLinkStream stream;
  static readonly byte[] chunk=new byte[65536];
  public static LiveLinkApplier Applier;
  public static int Messages;
  public static bool Connected=>socket!=null && socket.Connected;
  public static string Status=>Connected?"connected":"closed";

  public static bool Eof=>socket.Client.Poll(0,SelectMode.SelectRead)&&socket.Available==0
   &&socket.GetStream().Read(chunk,0,1)==0;
  public static bool Connect(int port){
   socket=new TcpClient("127.0.0.1",port);
   stream=new LiveLinkStream();
   if(Evidence.Enabled&&name=="controls")Evidence.Arm();
   Applier=new LiveLinkApplier();
   Messages=0;
   byte[] hello=Applier.Hello();
   if(Evidence.Enabled)hello=Evidence.Begin(hello);
   socket.GetStream().Write(hello,0,hello.Length);
   return true;
  }

  public static void Pump(){
   if(!Connected)return;
   var net=socket.GetStream();
   var timer=System.Diagnostics.Stopwatch.StartNew();
   while(timer.ElapsedMilliseconds<20){
    var msg=stream.Next();
    if(msg!=null){
     if(Evidence.Enabled&&name=="controls")Evidence.CheckListeners();
     Applier.Apply(msg);Messages++;
     if(Evidence.Enabled)Evidence.Message(msg);
     continue;
    }
    if(!net.DataAvailable)break;
    int n=net.Read(chunk,0,chunk.Length);
    if(n==0)throw new EndOfStreamException();
    if(Evidence.Enabled)Evidence.Wire(chunk,n);
    stream.Feed(chunk,n);
   }
   Applier.ExpireVolumes(EditorApplication.timeSinceStartup);
  }

  public static void Disconnect(){
   socket?.Close();
   socket=null;
   Applier?.CloseReceiver();
   Applier?.DisconnectVolumes();
   Applier=null;
  }
 }
 static string root=>Environment.GetEnvironmentVariable("VG_FOLDER");
 static string name=>Environment.GetEnvironmentVariable("VG_CASE");
 static double start,last;
 static int port, state, tick=1, msgs=-1;
 static bool rejoined;
 static G[] groups;
 static string FileAt(string s)=>Path.Combine(root,s);
 static string Q(object x)=>"\""+x+"\"";
 static string A(IEnumerable<string> s)=>"["+string.Join(",",s)+"]";
 static string Row(params string[] s)=>A(s.Select(x=>Q(x)));
 static void Log(string s)=>File.AppendAllText(FileAt("unity-trace.txt"),DateTime.UtcNow.ToString("o")+" "+s+"\n");
 static bool Safe=>Application.isBatchMode&&root!=null&&File.Exists(Path.Combine(Path.GetDirectoryName(Application.dataPath),".blendity-smoke-project"));
 public static void Start(){
  if(!Safe)throw new Exception("scratch only");
  if(Evidence.Prepare())return;
  SessionState.SetBool("VGProbe",true);
  EditorApplication.EnterPlaymode();
 }
 [InitializeOnLoadMethod]static void Reload(){
  if(!Safe||!SessionState.GetBool("VGProbe",false))return;
  if(Evidence.Enabled)Evidence.Initialize();
  start=EditorApplication.timeSinceStartup;
  EditorApplication.update+=Update;
 }
 static void End(int code){
  SessionState.EraseBool("VGProbe");EditorApplication.update-=Update;L.Disconnect();
  if(code==0&&name=="controls")Evidence.Finish();
  EditorApplication.Exit(code);
 }
 static bool Read(string f,out int v){
  v=0;
  try{return File.Exists(FileAt(f))&&int.TryParse(File.ReadAllText(FileAt(f)),out v);} catch(IOException){return false;}
 }
 static void Update(){
  try{
   if(!Evidence.Edit&&(!Application.isPlaying||!EditorApplication.isPlaying))return;
   double now=EditorApplication.timeSinceStartup;
   if(Evidence.Extra?now-start>420:now-start>600 || (state==0&&now-start>240))throw new Exception("timed out "+L.Status);
   if(Evidence.Extra&&Evidence.Barrier())return;
   if(File.Exists(FileAt("done.txt"))){
    if(Evidence.Enabled&&!Evidence.Extra&&tick!=(name=="mixed"?7:3))throw new InvalidDataException("early baseline done");
    Log("done");End(0);return;
   }
   if(state==0){
    if(!Read(Evidence.Generation==2?"port2.txt":"port.txt",out port))return;
    Log("connecting "+port+" "+name);
    if(!L.Connect(port))throw new Exception("connect");
    state=1;return;
   }
   L.Pump();
   if(state==1){
    if(!L.Connected||L.Messages==0)return;
    state=2;Log("connected");
   }
   if(!L.Connected)throw new Exception("lost "+L.Status);
   if(!Read("tick.txt",out int t)||t!=tick){last=now;return;}
   if(msgs!=L.Messages){msgs=L.Messages;last=now;return;}
   if(now-last<1)return;
   if(Evidence.Extra){Evidence.Observe();return;}
   if(name=="mansion"&&!rejoined){
    Log("initial "+Snapshot());rejoined=true;
    L.Disconnect();state=0;msgs=-1;return;
   }
   if(name=="mansion"&&!Route())return;
   var snap=Snapshot();
   var f="unity-"+tick;
   File.WriteAllText(FileAt(f+".json"),snap);Log(f+" messages "+msgs);
   if(Evidence.Enabled)Evidence.Baseline();
   File.WriteAllText(FileAt(f+".ok"),"");tick++;
  }catch(Exception ex){Log(ex.ToString());End(2);}
 }
 static G[] Groups()=>UnityEngine.Object.FindObjectsByType<G>(FindObjectsInactive.Include,FindObjectsSortMode.None).Where(g=>g.GroupId!=null&&g.GroupId!="").OrderBy(g=>g.GroupId,StringComparer.Ordinal).ToArray();
 [Serializable] public class Walk {
  public int stair,ticks;
  public string direction,method="controller";
  public bool reached;
 }
 // The controller stands in for Northlight's Walker on its own landing.
 static CapsuleCollider LandingWalker(){
  if(!L.Applier.Objects.TryGetValue(305,out var owner)||!owner||owner.name!="Walker")return null;
  var link=owner.GetComponent<BlendityLink>();
  if(!link||!link.ColliderRoot||link.ColliderRoot.parent!=owner.transform)return null;
  var solids=link.ColliderRoot.GetComponentsInChildren<Collider>(true);
  if(solids.Length!=1||!(solids[0] is CapsuleCollider c)||!c.enabled||c.isTrigger||!c.gameObject.activeInHierarchy)return null;
  var part=c.GetComponent<BlendityPart>();
  if(!part||part.Role!=BlendityPart.ColliderRole||part.ColliderId!="single"||part.GeneratedCollider!=c)return null;
  if(c.direction!=1||!Mathf.Approximately(c.radius,.3f)||!Mathf.Approximately(c.height,1.8f))return null;
  if(c.transform.lossyScale!=Vector3.one||c.transform.up!=Vector3.up)return null;
  return c.transform.TransformPoint(c.center)==new Vector3(26,.905f,-9.5f)?c:null;
 }
 static string Support(){
  var paths=new[]{
   new List<Vector3>{new Vector3(26,0,-9.5f)},
   new List<Vector3>{new Vector3(-6,0,10.95f)},
   new List<Vector3>{new Vector3(-27.5f,0,0)},
   new List<Vector3>{new Vector3(-2.4f,0,-15.5f)}};
  for(int i=0;i<20;i++){
   float y=.175f*(i+1),d=.35f*(i+.5f),a=.235619449f*(i+.5f);
   paths[0].Add(new Vector3(26,y,-8.5f+d));
   paths[3].Add(new Vector3(-4+1.6f*Mathf.Cos(a),y,-14+1.6f*Mathf.Sin(a)));
   if(i<10){
    paths[1].Add(new Vector3(-6,y,11.75f+d));
    paths[2].Add(new Vector3(-27.5f,y,1.5f+d));
   }else{
    if(i==10){
     paths[1].Add(new Vector3(-6,1.75f,16.25f));
     paths[2].Add(new Vector3(-27.5f,1.75f,6));
     paths[2].Add(new Vector3(-25.5f,1.75f,6));
    }
    float h=1.70625f+.179375f*(i-9);
    paths[1].Add(new Vector3(-5+(d-3.5f),h,16.25f));
    paths[2].Add(new Vector3(-25.5f,h,5-(d-3.5f)));
   }
  }
  paths[0].AddRange(new[]{new Vector3(26,3.5f,-1),new Vector3(26,3.5f,0),new Vector3(23,3.5f,0)});
  paths[1].AddRange(new[]{new Vector3(-1,3.5f,16.25f),new Vector3(0,3.5f,16.25f),new Vector3(0,3.5f,9)});
  paths[2].AddRange(new[]{new Vector3(-25.5f,3.5f,1),new Vector3(-25.5f,3.5f,0),new Vector3(-23,3.5f,0)});
  paths[3].AddRange(new[]{new Vector3(-3.5f,3.5f,-15.6f),new Vector3(0,3.5f,-15.6f),new Vector3(0,3.5f,-9)});
  var report=new List<string>();
  using(var log=new StreamWriter(FileAt("unity-support.txt"))){
   Physics.SyncTransforms();
   foreach(var hz in new[]{30,60,120})foreach(float speed in new[]{1.4f,2f})foreach(var course in paths)foreach(int dir in new[]{1,-1}){
    var way=course.ToArray();if(dir<0)Array.Reverse(way);
    Vector3 pos=way[0];bool ok=true;
    log.WriteLine("start "+pos+" "+dir+" "+hz+" "+speed);
    for(int i=1;i<way.Length;i++){
     Vector3 target=way[i],delta=target-pos;delta.y=0;
     int n=Mathf.Max(1,Mathf.CeilToInt(delta.magnitude*hz/speed));
     for(int j=0;j<n;j++){
      pos+=delta/n;
      var good=Physics.Raycast(pos+Vector3.up*.29f,Vector3.down,out var h,.58f,~0,QueryTriggerInteraction.Ignore);
      log.WriteLine(i+" "+pos.ToString("F5")+" "+good+" "+h.point.y);
      if(!good){ok=false;break;}
      pos.y=h.point.y;
     }
     if(!ok||Mathf.Abs(pos.y-target.y)>.29f){ok=false;break;}
    }
    report.Add(ok?"true":"false");
   }
  }
  var walker=LandingWalker();
  var walks=new List<string>();
  using(var trace=new StreamWriter(FileAt("unity-walks.txt"))){
   for(int i=0;i<paths.Length;i++)foreach(int sign in new[]{1,-1}){
    var way=paths[i].ToArray();
    if(sign<0)Array.Reverse(way);
    var actor=new GameObject("Stair probe");
    actor.transform.position=way[0]+Vector3.up*.04f;
    var motor=actor.AddComponent<CharacterController>();
    motor.height=1.7f; motor.radius=.18f; motor.center=Vector3.up*.85f;
    motor.stepOffset=.26f; motor.skinWidth=.02f; motor.minMoveDistance=0;
    Physics.SyncTransforms();
    if(i==0){
     if(walker)Physics.IgnoreCollision(motor,walker);
     Log("Stair 1 "+sign+" Walker 305 pair ignored "+(walker && Physics.GetIgnoreCollision(motor,walker)));
    }
    int ticks=0;
    bool reached=true;
    foreach(var target in way){
     reached=false;
     for(int t=0;t<420;t++){
      var delta=target-actor.transform.position; delta.y=0;
      motor.Move(Vector3.ClampMagnitude(delta,.03f)-Vector3.up*.04f);
      ticks++;
      var pos=actor.transform.position;
      trace.WriteLine(i+" "+sign+" "+ticks+" "+pos.ToString("F5"));
      var remaining=target-pos; remaining.y=0;
      if(delta.magnitude<.045f && remaining.magnitude<.045f && motor.isGrounded && Mathf.Abs(pos.y-target.y)<.27f){
       reached=true; break;
      }
     }
     if(!reached)break;
    }
    walks.Add(JsonUtility.ToJson(new Walk{stair=i+1,direction=sign>0?"up":"down",ticks=ticks,reached=reached}));
    actor.SetActive(false);
    UnityEngine.Object.Destroy(actor);
   }
  }
  File.WriteAllText(FileAt("unity-walks.json"),A(walks));
  return A(report);
 }
 [Serializable] public class Gain{public float value;}
 [Serializable] public class Fields{public Gain gain;}
 static string Edited(){
  var flags=BindingFlags.Instance|BindingFlags.NonPublic;
  string extra="";
  var winners=new List<string>();
  if(name=="northlight"){
   bool door=!Physics.Raycast(new Vector3(4.875f,1,.6f),Vector3.forward,4.2f,~0,QueryTriggerInteraction.Ignore);
   bool wall=Physics.Raycast(new Vector3(6.275f,1,.6f),Vector3.forward,out var wallHit,4.2f,~0,QueryTriggerInteraction.Ignore);
   Log("door clear "+door+" wall "+wall+" point "+wallHit.point);
   extra+=",\"doorClear\":"+(door?"true":"false")+",\"wallBlocked\":"+(wall?"true":"false");
  }
  var advance=typeof(G).GetMethod("AdvanceContacts",flags);var sample=typeof(G).GetMethod("Sample",flags);
  int count=name=="northlight"?1:name=="freight"?48:96;
  AudioSource channel=null;var levels=new Dictionary<float,string>();
  if(name=="festival"){
   extra+=",\"labels\":"+A(groups.Select(g=>Q(g.name.Substring(("Blendity Volume "+g.GroupId+" ").Length))))+",\"priorities\":"+A(groups.Select(g=>typeof(G).GetField("priority",flags).GetValue(g).ToString()));
   channel=new GameObject("channel").AddComponent<AudioSource>();channel.volume=0;
   for(int i=0;i<groups.Length;i++){
    var g=groups[i];
    var effect=((BlendityVolumeEffect[])typeof(G).GetField("effects",flags).GetValue(g)).Single(e=>e.purpose=="audio");float level=JsonUtility.FromJson<Fields>(effect.fieldsJson).gain.value;levels[level]=g.GroupId;Log("audio key "+effect.key+" level "+level);g.bindings=new[]{new BlendityVolumeBinding{purpose="audio",key=effect.key,audioSource=channel,value=level}};
   }
  }
  var old=Physics.simulationMode;
  Physics.simulationMode=SimulationMode.Script;
  try{
   for(int i=0;i<count;i++){
    var actor=new GameObject((400+i).ToString());var body=actor.AddComponent<Rigidbody>();body.isKinematic=true;
    var ball=actor.AddComponent<SphereCollider>();ball.radius=.01f;
    if(channel){
     var listener=actor.AddComponent<AudioListener>();
     foreach(var g in groups)g.listener=listener;
    }
    Vector3 outside=new Vector3(1000,1000,1000), target;
    if(name=="northlight")target=groups.Single().Triggers[0].bounds.center;
    else if(name=="freight")target=new Vector3((i%2)*10,1,0);
    else target=i%3==2?new Vector3(1,1,0):i%3==1?new Vector3(0,7,0):new Vector3(i%6==0?-1:10,1,0);
    occupied.Clear();
    for(int j=0;j<4;j++){
     body.position=j==0||j==3?outside:target;
     for(int sub=0;sub<3;sub++){
      Physics.SyncTransforms();Physics.Simulate(.02f);
      foreach(var g in groups){
       advance.Invoke(g,null);
       if(channel)sample.Invoke(g,new object[]{.02f});
      }
     }
     foreach(var g in groups){
      bool inside=g.IsOccupied(actor);
      if(inside==occupied.Contains(g.GroupId))continue;
      if(inside)occupied.Add(g.GroupId);else occupied.Remove(g.GroupId);
      events.Add("["+(4*i+j)+","+Q(actor.name)+","+Q(g.GroupId)+","+Q(inside?"Enter":"Exit")+"]");
     }
     Log("sample "+(4*i+j)+" "+actor.name+" "+body.position+" "+string.Join(",",occupied)+" "+(channel?channel.volume:0));
     if(channel&&j==2)winners.Add(Q(levels.TryGetValue(channel.volume,out var winner)?winner:"unknown"));
    }
    actor.SetActive(false);UnityEngine.Object.Destroy(actor);
   }
  }finally{Physics.simulationMode=old;}
  if(channel)extra+=",\"winners\":"+A(winners);
  return extra;
 }
 static string Snapshot(){
  groups=Groups();
  var owners=L.Applier.Objects.Where(k=>k.Value).ToDictionary(k=>k.Value.transform,k=>k.Key.ToString());
  var members=new List<string>();var parts=new List<string>();var meshes=new List<string>();
  foreach(var pair in L.Applier.Objects){
   var link=pair.Value?pair.Value.GetComponent<BlendityLink>():null;
   if(!link||!link.ColliderRoot)continue;
   string owner=pair.Key.ToString();
   owners.Add(link.ColliderRoot,owner);
   if(link.PackedBoxes==null||link.PackedBoxes.Length==0)continue;
   if(link.PackedBoxIds==null||link.PackedBoxIds.Length!=link.PackedBoxes.Length)throw new Exception("Invalid box IDs");
   for(int i=0;i<link.PackedBoxes.Length;i++){
    var box=link.PackedBoxes[i];
    if(!box||box.transform!=link.ColliderRoot||box.isTrigger)throw new Exception("Invalid solid box");
    if(box.enabled&&box.gameObject.activeInHierarchy)parts.Add("["+Q(owner)+","+Q(link.PackedBoxIds[i])+",false]");
   }
  }
  foreach(var g in groups){
   Log("group "+g.GroupId+" active "+g.Active+" bindings "+g.bindings.Length);
   if(g.bindings.Length!=0)throw new Exception("Unexpected local binding");
   if(g.Active)foreach(var c in g.Triggers){
    if(!c||!c.isTrigger||!c.enabled||!c.gameObject.activeInHierarchy)continue;
    var p=c.GetComponent<BlendityPart>();
    var part=p.Role=="volume"?c.name.Split(' ').Last():p.ColliderId;
    members.Add(Row(g.GroupId,owners[c.transform.parent],part));
    Log("member "+part+" bounds "+c.bounds);
   }
  }
  foreach(var p in UnityEngine.Object.FindObjectsByType<BlendityPart>(FindObjectsSortMode.None)){
   if(p.Role!=BlendityPart.ColliderRole||!p.GeneratedCollider||!p.GeneratedCollider.enabled)continue;
   string o=owners[p.transform.parent];
   if(p.ColliderId=="single"){
    if(p.GeneratedCollider is MeshCollider mc && mc.sharedMesh)meshes.Add(Q(o));
   }else parts.Add("["+Q(o)+","+Q(p.ColliderId)+","+(p.GeneratedCollider.isTrigger?"true":"false")+"]");
  }
  string extra=tick==2&&name!="mixed"?Edited():"";
  if(name=="northlight"&&tick==1){
   var mc=L.Applier.Objects[134].GetComponentInChildren<MeshCollider>();
   var hits=new List<string>();var raw=new List<string>();
   for(int i=0;i<20;i++)foreach(float r in new[]{.3f,.5f,.75f,1f,1.25f,1.5f,1.6f,1.75f,2f,2.2f})
    foreach(float f in new[]{.02f,.1f,.25f,.5f,.75f,.9f,.98f}){
     float a=(i+f)*.2356194490192345f;
     var pt=new Vector3(-4+r*Mathf.Cos(a),.175f*(i+1),-14+r*Mathf.Sin(a));
     bool hit=mc.Raycast(new Ray(pt+Vector3.up*.01f,Vector3.down),out RaycastHit h,.02f);
     raw.Add(pt.ToString("F7")+" "+h.point.ToString("F7"));
     hits.Add(hit&&Vector3.Distance(pt,h.point)<.0001f?"true":"false");
    }
   File.WriteAllLines(FileAt("unity-rays.txt"),raw);extra=",\"rays\":"+A(hits)+",\"support\":"+Support();
  }
  return "{\"groups\":"+A(groups.Select(g=>Q(g.GroupId)))+",\"members\":"+A(members.OrderBy(x=>x,StringComparer.Ordinal))+",\"parts\":"+A(parts.OrderBy(x=>x,StringComparer.Ordinal))+",\"meshes\":"+A(meshes.OrderBy(x=>x,StringComparer.Ordinal))+",\"syncEvents\":[],\"actions\":[],\"events\":"+A(events)+",\"weights\":"+A(weights.Select(k=>"[\"200\","+Q(k.Key)+","+A(k.Value)+"]"))+extra+"}";
 }
 static List<string> events=new List<string>();
 static SortedDictionary<string,List<string>> weights=new SortedDictionary<string,List<string>>();
 static HashSet<string> occupied=new HashSet<string>();
 static Rigidbody rb;static int step;static float stamp;
 static float[] path={-1,2,6,10,14,18,21};
 static bool Route(){
  if(!rb){
   groups=Groups();foreach(var g in groups)weights[g.GroupId]=new List<string>();
   rb=new GameObject("200").AddComponent<Rigidbody>();rb.isKinematic=true;rb.gameObject.AddComponent<SphereCollider>().radius=.01f;
   rb.position=new Vector3(path[0],2,2);stamp=Time.fixedTime;return false;
  }
  if(Time.fixedTime-stamp<.12f)return false;
  foreach(var g in groups){
   bool inside=g.IsOccupied(rb.gameObject);
   if(inside!=occupied.Contains(g.GroupId)){
    if(inside)occupied.Add(g.GroupId);else occupied.Remove(g.GroupId);
    events.Add("["+step+",\"200\","+Q(g.GroupId)+","+Q(inside?"Enter":"Exit")+"]");
   }
   var flags=BindingFlags.Instance|BindingFlags.NonPublic;
   var depth=typeof(G).GetField("depth",flags).GetValue(g);
   var dist=typeof(G).GetField("distance",flags).GetValue(g);
   var w=(float)depth.GetType().GetMethod("Measure").Invoke(depth,new object[]{rb.position,g.Triggers,dist});
   Log("depth "+step+" "+g.GroupId+" "+w);weights[g.GroupId].Add(Mathf.Clamp01(w).ToString("R",System.Globalization.CultureInfo.InvariantCulture));
  }
  ++step;if(step==path.Length)return true;
  rb.position=new Vector3(path[step],2,2);stamp=Time.fixedTime;return false;
 }

 // Separate receipts never supply values to the original baseline.
 static class Evidence {
  static VGPlan plan;
  static string Env(string key)=>Environment.GetEnvironmentVariable("VG_"+key);
  static bool Offline=>name=="offline";
  public static bool Edit=>name=="wall"||Offline;
  public static bool Extra=>Edit||name=="controls"||name=="effects"||name=="legacy";
  public static bool Enabled=>Env("SUPPLEMENT")=="1"&&(Extra||name=="mixed"||name=="freight");
  public static int Generation=1;
  static string Phase=>Offline?"offline":Extra?plan.phases[tick-1]:name;
  static string Token=>Offline?"offline":!Extra?root.Replace('\\','/'):Generation==1?plan.session:plan.reconnectedSession;
  static string Dir(string path)=>FileAt("unity/"+path);
  static string Project=>Path.GetDirectoryName(Application.dataPath);
  static int Pid=>System.Diagnostics.Process.GetCurrentProcess().Id;
  static int sequence;
  static bool closing,syncEnd;
  static string hello;
  static BoxCollider independent;
  static readonly List<string> frames=new List<string>();
  static readonly UTF8Encoding utf=new UTF8Encoding(false);
  static void Require(bool ok,string why){if(!ok)throw new InvalidDataException(why);}
  static void Create(string path,string body){
   using(var file=new StreamWriter(new FileStream(path,FileMode.CreateNew),utf))file.Write(body);
  }
  static void Publish(string path,string body){
   Create(path+".tmp",body);
   File.Move(path+".tmp",path);
  }
  [Serializable] class TextValue {public string value;}
  static string Str(string value){
   var json=JsonUtility.ToJson(new TextValue{value=value});
   return json.Substring(9,json.Length-10);
  }
  static string Bool(bool value)=>value?"true":"false";
  static void Record(string topic,string data,string details){
   string raw="unity/"+tick+"-"+(++sequence)+"-"+topic+".raw";
   Create(FileAt(raw),details);
   string line="{\"engine\":\"unity\",\"case\":"+Str(Offline?"wall":name)+",\"phase\":"+Str(Phase)+
    ",\"tick\":"+tick+",\"session\":"+Str(Token)+",\"generation\":"+Generation+",\"pid\":"+Pid+
    ",\"raw\":"+Str(raw)+",\"data\":"+data+"}";
   File.AppendAllText(Dir(topic+".jsonl"),line+"\n",utf);
  }
  static void Gap(string reason,string detail)=>Record("gaps","{\"reason\":"+Str(reason)+"}",detail);

  // Suppress editor discovery from assembly initialization, including offline import.
  [InitializeOnLoadMethod]static void Hold(){
   if(Safe&&(Enabled||Env("OFFLINE")!=null))LiveLinkClient.Held=true;
  }
  public static bool Prepare(){
   Require(Env("OFFLINE")==null||Offline,"unexpected offline flag");
   if(!Extra&&!Enabled)return false;
   Require(Enabled&&!LiveLinkClient.Busy,"requires supplemental isolated project");
   LiveLinkClient.Held=true;
   Require(Path.IsPathRooted(root)&&Path.GetFullPath(root)==Path.GetFullPath(Env("RUN")),"run folder");
   Require(Offline?Env("OFFLINE")=="1":!Directory.Exists(Dir("")),"stale journal or missing offline flag");
   if(!Offline)Require(!File.Exists(FileAt("done.txt"))&&!File.Exists(FileAt("unity.closed"))
     &&!Directory.EnumerateFiles(root,"unity-*.ok").Any(),"stale barrier files");
   if(!Edit)return false;
   Initialize();
   if(Offline){
    tick=4;Generation=0;
    Reopen();
    Wall();
    Log("offline done");EditorApplication.Exit(0);return true;
   }
   Require(!File.Exists(ScenePath),"existing wall scene");
   EditorSceneManager.NewScene(NewSceneSetup.EmptyScene,NewSceneMode.Single);
   start=EditorApplication.timeSinceStartup;
   EditorApplication.update+=Update;
   return true;
  }
  public static void Initialize(){
   if(Extra){
    plan=VGPlan.Parse(File.ReadAllText(FileAt("plan.json")),name,
      File.ReadAllText(Path.Combine(Project,".blendity-smoke-project")).Trim());
   }
   Directory.CreateDirectory(Dir(""));
  }
  public static byte[] Begin(byte[] bytes){
   // Create after the Play scene has loaded, before the first receiver apply.
   if(name=="mixed"){
    independent=new GameObject("Local Mixed control").AddComponent<BoxCollider>();
    independent.center=new Vector3(30,1,0);independent.size=new Vector3(1,2,1);
   }
   hello=utf.GetString(bytes);
   Require(hello.Contains("\"vg\":1"),"unexpected Unity hello");
   if(name=="legacy")hello=hello.Replace(",\"vg\":1","");
   Require(hello.Contains("\"vg\":1")==(name!="legacy"),"legacy negotiation");
   syncEnd=false;frames.Clear();
   Create(Dir(Generation+".hello"),hello);
   return utf.GetBytes(hello);
  }
  public static void Wire(byte[] bytes,int n){
   using(var file=new FileStream(Dir(Generation+".wire"),FileMode.Append))file.Write(bytes,0,n);
  }
  public static void Message(LiveLinkMessage m){
   frames.Add(m.Type);
   if(name=="controls"&&(m.Type=="sync"||m.Type=="sync_end"||m.Type=="vg1"))
    Trace("dispatched "+m.Type+" "+m.Json.GetString("group"));
   if(m.Type=="sync")syncEnd=false;
   if(m.Type=="sync_end")syncEnd=true;
   if(name=="controls")CheckListeners();
  }
  static void Receipt(){
   var caps=new List<string>();
   if(hello.Contains("\"vg\":1"))caps.Add("vg124");
   if(hello.Contains("\"ac\":"))caps.Add("ac");
   if(hello.Contains("\"ll125\":"))caps.Add("ll125");
   Record("sessions","{\"port\":"+port+",\"capabilities\":"+A(caps.Select(Str))+
    ",\"syncEnd\":"+Bool(syncEnd)+",\"messages\":"+L.Messages+",\"receiverSession\":"+Str(L.Applier.Session??"")+"}",
    hello+string.Join("\n",frames));
   Require(syncEnd&&frames.Contains("sync"),"missing snapshot");
   if(name!="controls"&&(tick==1||Phase=="reconnected"))
    Gap("No complete pre-apply callback window",string.Join("\n",frames));
  }
  public static bool Barrier(){
   if(File.Exists(FileAt("done.txt")))Require(tick==plan.phases.Length+1,"premature done");
   if(!closing)return false;
   if(!L.Eof){L.Pump();return true;}
   if(name=="controls")Trace("EOF before receiver disconnect");
   L.Disconnect();
   if(name=="controls")CheckListeners();
   Log("EOF generation "+Generation);
   Publish(FileAt("unity.closed"),Token);
   Generation++;closing=false;state=0;msgs=-1;
   start=EditorApplication.timeSinceStartup;
   return true;
  }
  public static void Observe(){
   Require(tick<=plan.phases.Length,"extra tick");
   L.Applier.Settle();
   Receipt();
   if(Edit)Wall();
   else{
    if(name=="effects"||Phase=="mansion")Profiles();
    if(name!="effects")Cross();
   }
   closing=Phase=="disabled"||Phase=="before";
   Publish(FileAt("unity-"+tick+".ok"),Token);
   tick++;start=EditorApplication.timeSinceStartup;
  }
  public static void Baseline(){
   Receipt();
   Physics.SyncTransforms();
   if(name=="mixed"){
    var hits=Physics.RaycastAll(new Vector3(30,1,-2),Vector3.forward,4,~0,QueryTriggerInteraction.Ignore);
    bool hit=independent&&hits.Any(h=>h.collider==independent);
    Record("mixed","{\"independentSolid\":"+Bool(hit)+"}",JsonUtility.ToJson(independent.bounds)+"\n"+
      string.Join("\n",hits.Select(h=>h.collider.GetInstanceID()+" "+h.point))+"\nlocal "+independent.GetInstanceID());
   }else if(tick==2)Cross();
  }

  const string ScenePath="Assets/VGWall.unity";
  const string CopyPath="unity/VGWall.unity";
  static string manualId;
  static BoxCollider manual;
  static string Digest(string path){
   using(var hash=System.Security.Cryptography.SHA256.Create())
   using(var file=File.OpenRead(path))
    return BitConverter.ToString(hash.ComputeHash(file)).Replace("-","").ToLowerInvariant();
  }
  [Serializable] class Seal {public string id,sha,session;public int pid;}
  static void Reopen(){
   var seal=JsonUtility.FromJson<Seal>(File.ReadAllText(Dir("seal.json")));
   Require(seal.pid!=Pid&&seal.session==plan.reconnectedSession,"fresh process and matching wall required");
   Require(seal.sha==Digest(ScenePath)&&seal.sha==Digest(FileAt(CopyPath)),"saved scene changed");
   manualId=seal.id;
   EditorSceneManager.NewScene(NewSceneSetup.EmptyScene,NewSceneMode.Single);
   AssetDatabase.ImportAsset(ScenePath,ImportAssetOptions.ForceUpdate|ImportAssetOptions.ForceSynchronousImport);
   EditorSceneManager.OpenScene(ScenePath,OpenSceneMode.Single);
   Require(!LiveLinkClient.Busy&&!L.Connected&&LiveLinkClient.Held&&seal.sha==Digest(ScenePath),"offline isolation");
  }
  static void Solid(BoxCollider box,Transform parent,Vector3 center,Vector3 size){
   Require(box&&box.transform==parent&&box.enabled&&!box.isTrigger&&box.gameObject.activeInHierarchy
    &&!box.attachedRigidbody&&box.center==center&&box.size==size,"wrong box "+center);
  }
  static void Identity(Transform t){
   Require(t.localPosition==Vector3.zero&&t.localRotation==Quaternion.identity&&t.localScale==Vector3.one,"wall transform");
  }
  static void Wall(){
   var scene=UnityEngine.SceneManagement.SceneManager.GetActiveScene();
   var owner=scene.GetRootGameObjects().SelectMany(o=>o.GetComponentsInChildren<BlendityLink>(true)).Single(o=>o.Id==10);
   var generated=owner.ColliderRoot;
   Require(generated&&generated.parent==owner.transform&&owner.PackedBoxes.Length==66
    &&owner.PackedBoxIds.Length==66&&owner.PackedBoxes.Distinct().Count()==66,"packed inventory");
   Identity(owner.transform);Identity(generated);
   if(tick==1){
    Require(owner.GetComponents<Collider>().Length==0,"unexpected local shape");
    manual=owner.gameObject.AddComponent<BoxCollider>();
    manual.center=new Vector3(.125f,0,0);manual.size=Vector3.one*.1f;
   }
   if(!Offline){
    Require(owner.gameObject==L.Applier.Objects[10],"wrong installed owner");
    L.Applier.FlushMeshAssets();
    EditorSceneManager.MarkSceneDirty(scene);
    Require(EditorSceneManager.SaveScene(scene,ScenePath),"save failed");
   }
   var local=owner.GetComponents<BoxCollider>().Single();
   var gid=GlobalObjectId.GetGlobalObjectIdSlow(local);
   string id=gid.ToString();
   if(tick==1)manualId=id;
   Require(gid.targetObjectId!=0&&id==manualId&&(Offline||manual==local),"replaced manual collider");
   Solid(local,owner.transform,new Vector3(.125f,0,0),Vector3.one*.1f);
   bool managed=owner.PackedBoxes.Contains(local)||owner.GetComponentsInChildren<BlendityPart>(true).Any(p=>p.GeneratedCollider==local);
   Require(!managed&&owner.GetComponentsInChildren<Collider>(true).Length==67,"extra or managed local collider");
   var details=new StringBuilder();
   details.AppendLine(Path.GetFullPath(ScenePath)+" "+Digest(ScenePath));
   details.AppendLine("owner "+owner.Id+" "+owner.transform.localToWorldMatrix.ToString("F7"));
   details.AppendLine("root "+generated.localToWorldMatrix.ToString("F7"));
   details.AppendLine("manual "+id+" "+local.center.ToString("F7")+" "+local.size.ToString("F7"));
   for(int i=0;i<66;i++){
    var box=owner.PackedBoxes[i];
    float x=i%11-5-(tick>=3&&i%11==0?.25f:0);
    Require(owner.PackedBoxIds[i]==(i+1).ToString(),"part order");
    Solid(box,generated,new Vector3(x,i/11+.5f,0),new Vector3(.75f,.75f,.25f));
    details.AppendLine(owner.PackedBoxIds[i]+" "+GlobalObjectId.GetGlobalObjectIdSlow(box)+" "+
      box.center.ToString("F7")+" "+box.size.ToString("F7")+" "+box.enabled+" "+box.isTrigger);
   }
   string saved="";
   if(tick==3){
    File.Copy(ScenePath,FileAt(CopyPath));
    Create(Dir("seal.json"),JsonUtility.ToJson(new Seal{id=id,sha=Digest(ScenePath),pid=Pid,session=Token}));
   }
   if(tick>=3)saved=",\"savedPath\":"+Str(CopyPath)+",\"savedSha256\":"+Str(Digest(ScenePath));
   Record("wall","{\"parts\":"+A(owner.PackedBoxIds.Select(Str))+",\"manualId\":"+Str(id)+
    ",\"manualCenterMm\":"+Mathf.RoundToInt(local.center.x*1000)+",\"manualManaged\":"+Bool(managed)+
    ",\"firstXmm\":"+Mathf.RoundToInt(owner.PackedBoxes[0].center.x*1000)+
    ",\"networkConnected\":"+Bool(L.Connected||LiveLinkClient.Busy)+saved+"}",details.ToString());
  }

  static readonly BindingFlags hidden=BindingFlags.Instance|BindingFlags.NonPublic;
  static readonly List<string> callbacks=new List<string>();
  static BlendityVolumeEffect[] Effects(G group)=>
   (BlendityVolumeEffect[])typeof(G).GetField("effects",hidden).GetValue(group);
  // These are local binding slots only. The applier indexes them by serialized ID
  // and is solely responsible for installing profiles, activation and geometry.
  static readonly Dictionary<string,G> slots=new Dictionary<string,G>();
  static readonly List<Func<bool>> listeners=new List<Func<bool>>();
  static readonly VGCallbackAudit siteAudit=new VGCallbackAudit();
  static readonly StringBuilder window=new StringBuilder();
  static int cursor;
  static GameObject crossing;
  static string target;
  static bool otherActor;
  static int siteIndex=-1;
  static void Trace(string detail){
   string line=DateTime.UtcNow.ToString("o")+" tick="+tick+" generation="+Generation+" "+detail;
   window.AppendLine(line);
   File.AppendAllText(Dir("listener-windows.txt"),line+"\n",utf);
  }
  public static void Finish(){
   CheckListeners();
   Trace("receiver disconnected");
   Require(cursor==callbacks.Count,"late callbacks after final crossing");
  }
  public static void Arm(){
   if(Generation==1)Bind();
   CheckListeners();
   Trace("armed before receiver construction");
  }
  public static void CheckListeners(){
   Require(listeners.Count==2&&listeners.All(check=>check()),"lost alarm observer");
  }
  static void Bind(){
   Require(!GameObject.Find(LiveLinkApplier.RootName)&&Groups().Length==0,"expected empty controls scene");
   var parent=new GameObject(LiveLinkApplier.RootName).transform;
   foreach(string id in new[]{"101","200"}){
    var group=new GameObject("Local alarm slot "+id).AddComponent<G>();
    group.transform.SetParent(parent,false);
    typeof(G).GetField("groupId",hidden).SetValue(group,id);
    slots.Add(id,group);
    var binding=new BlendityVolumeBinding{key="alarm",purpose="trigger"};
    void Capture(string kind,GameObject actor){
     var row=A(new[]{DateTime.UtcNow.ToString("o"),tick.ToString(),group.GroupId,binding.key,kind,actor?actor.name:"<removed>"}.Select(Str));
     File.AppendAllText(Dir("callbacks.txt"),row+"\n",utf);
     Trace("site="+siteIndex+" "+row);
     callbacks.Add(kind);
     if(crossing&&(actor!=crossing||id!=target||siteIndex!=0))otherActor=true;
    }
    binding.enter.AddListener(a=>Capture("Enter",a));
    binding.stay.AddListener(a=>Capture("Stay",a));
    binding.exit.AddListener(a=>Capture("Exit",a));
    binding.cancel.AddListener(a=>Capture("Cancel",a));
    group.bindings=new[]{binding};
    var hooks=new[]{binding.enter,binding.stay,binding.exit,binding.cancel};
    var field=typeof(BlendityActorEvent).GetField("listeners",hidden);
    var actions=hooks.Select(h=>((System.Collections.IEnumerable)field.GetValue(h)).Cast<object>().Single()).ToArray();
    listeners.Add(()=>group&&group.isActiveAndEnabled&&group.transform.parent==parent&&group.GroupId==id&&
     group.bindings.Length==1&&group.bindings[0]==binding&&binding.key=="alarm"&&binding.purpose=="trigger"&&
     hooks.SequenceEqual(new[]{binding.enter,binding.stay,binding.exit,binding.cancel})&&hooks.Select((h,i)=>
      ((System.Collections.IEnumerable)field.GetValue(h)).Cast<object>().Contains(actions[i])).All(ok=>ok));
    Trace("listener "+id+" instance="+group.GetInstanceID()+" key="+binding.key);
   }
  }
  static void Profiles(){
   var pairs=new List<string>();
   var raw=new StringBuilder();
   foreach(var group in Groups()){
    raw.AppendLine(group.name+" active="+group.Active);
    foreach(var effect in Effects(group)){
     pairs.Add(Row(group.GroupId,effect.id));
     raw.AppendLine(JsonUtility.ToJson(effect)+" "+group.GetBindingStatus(effect.id));
    }
   }
   string detail="Unity groups\n"+raw;
   Record(name=="effects"?"effects":"mansion","{\"profiles\":"+A(pairs)+"}",detail);
   Gap(name=="effects"?"No bound render volume, water, weather or settled navigation route in disposable project":
    "Member labels unavailable in VG1",detail);
  }

  static bool Site(int id,Vector3 center,StringBuilder raw){
   var origin=center-Vector3.forward*3;
   var hits=Physics.RaycastAll(origin,Vector3.forward,6,~0,QueryTriggerInteraction.Collide);
   raw.AppendLine("site "+id+" ray "+origin+" +z 6 count "+hits.Length);
   foreach(var hit in hits)raw.AppendLine("hit "+hit.collider.GetInstanceID()+" "+hit.point.ToString("F7"));
   if(!L.Applier.Objects.TryGetValue(id,out var owner)||!owner){
    Require(id!=20||name!="controls","missing trigger owner");
    raw.AppendLine("owner missing");return false;
   }
   bool found=false;
   foreach(var c in owner.GetComponentsInChildren<Collider>(true)){
    var part=c.GetComponent<BlendityPart>();
    raw.AppendLine(c.GetInstanceID()+" "+c.GetType().Name+" "+c.bounds+" enabled="+c.enabled+
     " active="+c.gameObject.activeInHierarchy+" trigger="+c.isTrigger+" part="+(part?part.ColliderId:"none"));
    if(c.GetComponentInParent<BlendityLink>()!=owner.GetComponent<BlendityLink>()||!hits.Any(h=>h.collider==c))continue;
    if(!part||part.Role!=BlendityPart.ColliderRole||part.GeneratedCollider!=c)continue;
    if(id==20?c.isTrigger&&part.ColliderId=="1":!c.isTrigger&&(id==22?c is MeshCollider:c is BoxCollider))
     found=true;
   }
   if(name=="controls"&&id==20){
    var triggers=hits.Where(h=>h.collider.isTrigger).ToArray();
    Require(found?triggers.Length==1&&slots["200"].Triggers.Contains(triggers[0].collider):
     triggers.Length==0&&!owner.GetComponentsInChildren<Collider>().Any(c=>c.enabled&&c.isTrigger),
     "unexpected or misplaced site trigger");
   }
   return found;
  }
  static void Cross(){
   var raw=new StringBuilder();
   var current=Groups();
   bool controls=name=="controls", mansion=controls&&tick==1;
   target=mansion?"101":"200";
   if(controls){
    CheckListeners();
    Require(current.Single(g=>g.GroupId==target)==slots[target],"replaced alarm group");
    Trace("crossing start group="+target+" instance="+slots[target].GetInstanceID());
   }
   bool ready=false;
   foreach(var g in current){
    raw.AppendLine(g.name+" active="+g.Active);
    foreach(var e in Effects(g)){
     var status=g.GetBindingStatus(e.id);
     raw.AppendLine(JsonUtility.ToJson(e)+" "+status);
     if(controls&&e.purpose=="trigger")
      Require(g==slots[target]&&e.key=="alarm"&&e.id=="43","unexpected trigger mapping");
     ready|=controls&&g==slots[target]&&e.id=="43"&&e.key=="alarm"&&e.purpose=="trigger"&&status==BlendityVolumeStatus.Ready;
    }
   }
   int first=callbacks.Count;
   var actor=new GameObject("Crossing");
   crossing=actor;otherActor=false;
   var body=actor.AddComponent<Rigidbody>();body.isKinematic=true;
   actor.AddComponent<SphereCollider>().radius=.05f;
   var old=Physics.simulationMode;
   Physics.simulationMode=SimulationMode.Script;
   bool[] hit=new bool[3];
   try{
    var advance=typeof(G).GetMethod("AdvanceContacts",hidden);
    for(int i=0;i<(mansion?1:name=="freight"?2:3);i++){
     siteIndex=i;
     bool freight=name=="freight";
     var center=new Vector3(i*(freight?10:5),1,freight?10:0);
     Physics.SyncTransforms();
     if(mansion){
      Require(ready,"missing mansion alarm");
      var trigger=slots[target].Triggers.First(c=>c&&c.isTrigger&&c.enabled&&c.gameObject.activeInHierarchy);
      center=trigger.bounds.center;
      hit[i]=Physics.OverlapSphere(center,.05f,~0,QueryTriggerInteraction.Collide).Contains(trigger);
      raw.AppendLine("alarm "+trigger.GetInstanceID()+" "+trigger.bounds);
     }else if(!freight)hit[i]=Site(20+i,center,raw);
     else{
      var sensor=L.Applier.Objects[9001+i].GetComponentsInChildren<BlendityPart>()
       .Single(p=>p.ColliderId=="2").GeneratedCollider;
      Require(sensor&&sensor.isTrigger&&!current.Any(g=>g.Triggers.Contains(sensor))&&
       Physics.OverlapSphere(center,.05f,~0,QueryTriggerInteraction.Collide).Contains(sensor),"untagged site");
      raw.AppendLine("untagged "+sensor.GetInstanceID()+" "+sensor.bounds);
     }
     for(int step=-12;step<=12;step++){
      body.position=center+Vector3.forward*(step*.25f);
      Physics.SyncTransforms();Physics.Simulate(.02f);
      foreach(var g in current)advance.Invoke(g,null);
      raw.AppendLine(body.position.ToString("F7")+" occupied "+string.Join(",",current.Where(g=>g.IsOccupied(actor)).Select(g=>g.GroupId)));
     }
    }
   }finally{
    Physics.simulationMode=old;actor.SetActive(false);UnityEngine.Object.Destroy(actor);
   }
   crossing=null;siteIndex=-1;
   var kinds=callbacks.Skip(first).ToArray();
   raw.AppendLine("crossing callbacks "+string.Join(",",kinds));
   if(controls&&!mansion)Record("toggles","{\"trigger\":"+Bool(hit[0])+",\"primitive\":"+Bool(hit[1])+
     ",\"mesh\":"+Bool(hit[2])+"}",raw.ToString());
   if(name=="legacy"){
    Record("legacy","{\"traffic\":"+Bool(L.Messages>0&&L.Applier.Objects.Count>0)+
     ",\"vgFrames\":"+frames.Count(f=>f=="vg1")+"}",raw.ToString());
    Gap("No bound legacy actions observer",raw.ToString());
   }else if(controls){
    CheckListeners();
    var prior=callbacks.Skip(cursor).Take(first-cursor).ToArray();
    var group=slots[target];
    var audit=mansion?new VGCallbackAudit():siteAudit;
    bool retired=!group.Active&&group.Triggers.Length==0&&Effects(group).Length==0;
    bool disabled=Phase=="triggerOff"||Phase=="disabled"||Phase=="disabledReconnect";
    bool sync=mansion||Phase=="disabledReconnect";
    Trace("crossing end ready="+ready+" retired="+retired+" sync="+sync+" prior="+prior.Length);
    raw.Append(window);
    string syncData=sync?",\"syncObserved\":true,\"syncEvents\":"+A(prior.Select(Str)):"";
    string data="{\"events\":"+A(kinds.Select(Str))+",\"observed\":true"+syncData+"}";
    if(ready)Record("events",data,raw.ToString());
    else if(disabled&&retired&&audit.Proven&&!hit[0])Record("events",data,raw.ToString());
    else Gap("No verified alarm listener for crossing",raw.ToString());
    if(!audit.Accept(disabled,ready,retired,hit[0],otherActor,prior,kinds))
     Gap("Alarm control or callback sequence failed",raw.ToString());
    window.Clear();cursor=callbacks.Count;
   }else Gap("No ready trigger callback for crossing",raw.ToString());
  }
 }
}

// A retired group loses its effect. Only a previously demonstrated listener
// can cover that interval. The restored crossing must independently pass again.
public sealed class VGCallbackAudit {
 public bool Proven {get;private set;}
 public bool Accept(bool disabled,bool ready,bool retired,bool hit,bool foreign,string[] prior,string[] events){
  if(foreign||prior.Length!=0)return false;
  if(disabled)return Proven&&retired&&!ready&&!hit&&events.Length==0;
  if(!ready||retired||!hit||!events.SequenceEqual(new[]{"Enter","Exit"}))return false;
  Proven=true;
  return true;
 }
}

// Keep the disposable plan reader independent of editor state for CPU protocol checks.
public sealed class VGPlan {
 public string session,reconnectedSession;
 public string[] phases;

 static bool Token(string value)=>value!=null&&value.Length==32&&
  value.All(c=>(c>='0'&&c<='9')||(c>='a'&&c<='f'));

 public static VGPlan Parse(string json,string launch,string revision){
  var row=MiniJson.Parse(json,true) as Dictionary<string,object>;
  string scenario=launch=="offline"?"wall":launch;
  string expected;
  switch(scenario){
   case "controls":expected="mansion enabled triggerOff primitiveOff meshOff disabled disabledReconnect restored";break;
   case "wall":expected="before reconnected refreshed";break;
   case "legacy":expected="legacy";break;
   case "effects":expected="effects changed";break;
   default:throw new InvalidDataException("unknown Unity plan");
  }
  var phases=row.GetList("phases").Select(p=>p as string).ToArray();
  if(row.GetString("case")!=scenario||!phases.SequenceEqual(expected.Split(' ')))
   throw new InvalidDataException("wrong plan");
  if(string.IsNullOrEmpty(revision)||row.GetString("revision")!=revision)
   throw new InvalidDataException("revision");

  string first=row.GetString("session",null),second=row.GetString("reconnectedSession",null);
  bool restart=scenario=="controls"||scenario=="wall";
  if(!Token(first)||(restart?(!Token(second)||first==second):second!=""))
   throw new InvalidDataException("session tokens");
  return new VGPlan{session=first,reconnectedSession=second,phases=phases};
 }
}
