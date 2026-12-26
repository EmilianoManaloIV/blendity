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

  public static bool Connect(int port){
   socket=new TcpClient("127.0.0.1",port);
   stream=new LiveLinkStream();
   Applier=new LiveLinkApplier();
   Messages=0;
   byte[] hello=Applier.Hello();
   socket.GetStream().Write(hello,0,hello.Length);
   return true;
  }

  public static void Pump(){
   if(!Connected)return;
   var net=socket.GetStream();
   var timer=System.Diagnostics.Stopwatch.StartNew();
   while(timer.ElapsedMilliseconds<20){
    var msg=stream.Next();
    if(msg!=null){Applier.Apply(msg);Messages++;continue;}
    if(!net.DataAvailable)break;
    int n=net.Read(chunk,0,chunk.Length);
    if(n==0)throw new EndOfStreamException();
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
  SessionState.SetBool("VGProbe",true);
  EditorApplication.EnterPlaymode();
 }
 [InitializeOnLoadMethod]static void Reload(){
  if(!Safe||!SessionState.GetBool("VGProbe",false))return;
  start=EditorApplication.timeSinceStartup;
  EditorApplication.update+=Update;
 }
 static void End(int code){
  SessionState.EraseBool("VGProbe");EditorApplication.update-=Update;L.Disconnect();EditorApplication.Exit(code);
 }
 static bool Read(string f,out int v){
  v=0;
  try{return File.Exists(FileAt(f))&&int.TryParse(File.ReadAllText(FileAt(f)),out v);} catch(IOException){return false;}
 }
 static void Update(){
  try{
   if(!Application.isPlaying||!EditorApplication.isPlaying)return;
   double now=EditorApplication.timeSinceStartup;
   if(now-start>600 || (state==0&&now-start>240))throw new Exception("timed out "+L.Status);
   if(File.Exists(FileAt("done.txt"))){Log("done");End(0);return;}
   if(state==0){
    if(!Read("port.txt",out port))return;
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
   if(name=="mansion"&&!rejoined){
    Log("initial "+Snapshot());rejoined=true;
    L.Disconnect();state=0;msgs=-1;return;
   }
   if(name=="mansion"&&!Route())return;
   var snap=Snapshot();
   var f="unity-"+tick;
   File.WriteAllText(FileAt(f+".json"),snap);Log(f+" messages "+msgs);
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
}
