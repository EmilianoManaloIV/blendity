// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Text.Json;
using System.Collections.Generic;
using UnityEngine;
using UnityEditor;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        const string Wall = "v1/house/room/i1/wall";
        void Baseline(string field="transform", string target=Wall, string id="42", string revision="7", string sequence="9")
        {
            Input(JsonSerializer.Serialize(new {
                t="ll125_edit_base", v=1, feature="edits", peer=Peer, scene=Scene,
                session=Session, id, target, field, @base=revision, sequence
            }));
        }

        void Receipt(string status, string sequence="9")
        {
            Input(JsonSerializer.Serialize(new {
                t="ll125_ack", v=1, feature="edits", peer=Peer, scene=Scene,
                session=Session, kind="ack", version=1, project=Scene, origin=Peer,
                sequence, status, revision="8"
            }));
        }

        static void Check(bool ok, string description)
        {
            if (!ok) throw new Exception(description);
            Console.WriteLine("PASS " + description);
        }

        public static void RunChecks()
        {
            var sent = LiveLinkClient.Sent;
            var a = new LiveLinkApplier();
            var offers = new Dictionary<string,int>();
            a.Offer1097(offers);
            Check(offers["edits"] == 1, "negotiates return edits");
            var wall = a.Link(42);
            Selection.gameObjects = new[]{wall};
            a.Press();
            Check(sent.Count==0, "legacy peer sends nothing");
            a.Baseline(target:"v1/foreign/room/i1/wall");
            wall.transform.localPosition=new Vector3(2,0,0);
            a.Press();
            Check(sent.Count==0, "foreign binding ignored");
            a.Baseline();
            a.Press();
            Check(sent.Count==0, "imported value never echoed");
            wall.transform.localPosition=new Vector3(1,0,0);
            var secondary=a.Link(43);
            Selection.gameObjects = new[]{secondary};
            a.Baseline(id:"43");
            secondary.transform.localPosition=new Vector3(3,0,0);
            a.Press();
            Check(sent.Count==0, "duplicate target and unselected change ignored");
            Selection.gameObjects = new[]{wall};
            a.Press();
            Check(sent.Count==1, "one proposal for selected wall");
            var first = JsonDocument.Parse(sent[0]).RootElement;
            var changes = first.GetProperty("changes");
            Check(first.GetProperty("sequence").GetString()=="9" &&
                  first.GetProperty("origin").GetString()=="unity1" &&
                  first.GetProperty("project").GetString()=="house" &&
                  changes.GetArrayLength()==1 &&
                  changes[0].GetProperty("target").GetString()==Wall &&
                  changes[0].GetProperty("field").GetString()=="transform" &&
                  changes[0].GetProperty("base").GetString()=="7" &&
                  changes[0].GetProperty("value").GetString()=="[1,0,0,0,0,0,1,1,1,1]",
                  "original field revision and Unity local TRS order");
            a.Receipt("applied", "8");
            a.Press();
            Check(sent.Count==1, "wrong receipt cannot unlock a pending proposal");
            a.Close1097();

            var b = new LiveLinkApplier { Session="s2" };
            var copy=b.Link(42);
            Selection.gameObjects=new[]{copy};
            b.Baseline();
            copy.transform.localPosition=new Vector3(3,0,0);
            b.Press("Retry pending edits");
            Check(sent.Count==2, "retry survives reconnect");
            var retry = JsonDocument.Parse(sent[1]).RootElement;
            Check(retry.GetProperty("session").GetString()=="s2" &&
                  retry.GetProperty("sequence").GetString()=="9" &&
                  retry.GetProperty("changes").GetRawText()==changes.GetRawText(),
                  "retry retains immutable proposal across a new session");
            b.Receipt("conflict");
            b.Press();
            Check(sent.Count==2 && copy.transform.localPosition.x==3 && b.Objects.Count==1,
                  "conflict leaves newer local work and linked count intact");
            TestBatch();
            TestImport();
            TestOffline();
            TestDelayed();
        }

        static void TestDelayed()
        {
            var sent=LiveLinkClient.Sent;
            sent.Clear();
            var a=new LiveLinkApplier();
            var wall=a.Link(42);
            var parent=a.Link(43);
            Selection.gameObjects=new[]{wall};
            a.Baseline(target:"v1/house/room/i2/group",id:"43",sequence:"10");
            a.Baseline("hierarchy",sequence:"10");
            a.Input(@"{""t"":""object"",""id"":43}");
            wall.transform.parent=parent.transform;
            a.Press();
            Check(sent.Count==0,"late parent import never echoes hierarchy");
            a.Baseline(sequence:"10");
            a.Baseline(sequence:"9");
            wall.transform.localPosition=new Vector3(1,0,0);
            a.Press();
            Check(sent.Count==1 && JsonDocument.Parse(sent[0]).RootElement.GetProperty("sequence").GetString()=="10",
                  "delayed baseline cannot roll back sequence");
            a.Receipt("applied","10");
            a.Baseline(sequence:"10");
            wall.transform.localPosition=new Vector3(2,0,0);
            a.Press();
            Check(sent.Count==1,"consumed sequence cannot reopen after ack");
        }

        static void TestOffline()
        {
            var sent=LiveLinkClient.Sent;
            sent.Clear();
            var a=new LiveLinkApplier();
            var wall=a.Link(42);
            Selection.gameObjects=new[]{wall};
            a.Baseline();
            a.Close1097();
            a.Bound=false;
            wall.transform.localPosition=new Vector3(4,0,0);
            StageOffline1097();
            Check(sent.Count==0,"offline edits staged locally");
            var b=new LiveLinkApplier { Peer="unity2", Session="s4" };
            var rebound=b.Link(42);
            Selection.gameObjects=new[]{rebound};
            b.Baseline(revision:"8", sequence:"1");
            Check(sent.Count==0,"new connection never sends implicitly");
            b.Press("Retry pending edits");
            Check(sent.Count==1,"explicit retry sends offline edits under new connection");
            var proposal=JsonDocument.Parse(sent[0]).RootElement;
            var row=proposal.GetProperty("changes")[0];
            Check(proposal.GetProperty("origin").GetString()=="unity2" &&
                  proposal.GetProperty("sequence").GetString()=="1" &&
                  row.GetProperty("base").GetString()=="7" &&
                  row.GetProperty("value").GetString()=="[4,0,0,0,0,0,1,1,1,1]",
                  "offline proposal retains pre-conflict base and local value");
            b.Receipt("conflict","1");
            b.Press();
            Check(sent.Count==1,"offline conflict stops repeated sends");
        }

        static void TestImport()
        {
            var sent=LiveLinkClient.Sent;
            sent.Clear();
            var a=new LiveLinkApplier();
            var wall=a.Link(42);
            Selection.gameObjects=new[]{wall};
            a.Baseline();
            a.Input(@"{""t"":""transform"",""id"":42}");
            wall.transform.localPosition=new Vector3(2,0,0);
            a.Press();
            Check(sent.Count==0,"legacy transform import invalidates capture");
            a.Baseline(revision:"8");
            a.Input(@"{""t"":""pose"",""bones"":[[42,1,0,0,0,0,0,1,1,1,1]]}");
            wall.transform.localPosition=new Vector3(1,0,0);
            a.Press();
            Check(sent.Count==0,"imported bone pose never echoed");
            a.Baseline(revision:"9");
            wall.transform.localPosition=new Vector3(float.NaN,0,0);
            a.Press();
            Check(sent.Count==0,"non-finite transform rejected");
            wall.transform.localPosition=new Vector3(3,0,0);
            wall.Persistent=true;
            a.Press();
            Check(sent.Count==0,"prefab asset excluded");
            wall.Persistent=false;
            var group=new GameObject[32];
            group[0]=wall;
            for (int i=1; i<group.Length; i++)
            {
                group[i]=a.Link(42+i);
                a.Baseline(target:Wall+new string('w',64)+i,id:(42+i).ToString());
                group[i].transform.localPosition=new Vector3(9,8,7);
            }
            Selection.gameObjects=group;
            a.Press();
            Check(sent.Count==0,"oversized batch rejected atomically");
        }

        static void TestBatch()
        {
            var sent=LiveLinkClient.Sent;
            sent.Clear();
            var a=new LiveLinkApplier { Session="s3" };
            var wall=a.Link(42);
            var parent=a.Link(43);
            Selection.gameObjects=new[]{wall};
            var lamp=wall.AddComponent<Light>();
            var camera=wall.AddComponent<Camera>();
            var paint=wall.AddComponent<Renderer>().sharedMaterial;
            var mesh=wall.AddComponent<MeshFilter>().sharedMesh;
            var box=wall.AddComponent<BoxCollider>();
            a.Baseline(target:"v1/house/room/i2/group",id:"43");
            a.Baseline("mesh");
            mesh.triangles=new[]{0,2,1};
            a.Press();
            Check(sent.Count==0,"changed triangle winding rejected");
            mesh.triangles=new[]{0,1,2};
            mesh.vertices=new Vector3[4];
            a.Press();
            Check(sent.Count==0, "different vertex count with unchanged indices rejected");
            mesh.vertices=new[]{new Vector3(),new Vector3(1,0,0),new Vector3(0,1,0)};
            foreach (var field in new[]{"light","camera","material","collider","hierarchy","transform"})
                a.Baseline(field);

            lamp.intensity=2;
            camera.fieldOfView=80;
            paint.value.r=0.5f;
            mesh.vertices[0].x=0.25f;
            box.isTrigger=true;
            wall.transform.parent=parent.transform;
            wall.transform.localScale=new Vector3(2,1,1);
            a.Press();
            Check(sent.Count==1, "multiple edits form one batch");
            var changes=JsonDocument.Parse(sent[0]).RootElement.GetProperty("changes");
            var fields=new HashSet<string>();
            foreach (var row in changes.EnumerateArray())
            {
                string field=row.GetProperty("field").GetString();
                fields.Add(field);
                if (field=="hierarchy")
                    Check(row.GetProperty("value").GetString()=="v1/house/room/i2/group",
                          "parent identified by stable key");
            }
            Check(changes.GetArrayLength()==7 && fields.SetEquals(new[]{"light","camera","material",
                  "mesh","collider","hierarchy","transform"}), "all seven eligible fields sent exactly once");
            a.Receipt("applied");
            a.Receipt("applied");
            a.Press();
            Check(sent.Count==1 && wall.transform.parent==parent.transform && paint.value.r==0.5f,
                  "repeated acknowledgement never echoes or mutates local edits");
        }
    }
}
