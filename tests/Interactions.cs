using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Drawing;
using System.Threading.Tasks;
using System.Windows.Forms;

sealed partial class Smoke {
    [DllImport("user32")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32")] static extern void keybd_event(byte key,byte scan,int flags,IntPtr data);
    static void WinD(){
        keybd_event(0x5b,0,0,0);keybd_event(0x44,0,0,0);
        keybd_event(0x44,0,2,0);keybd_event(0x5b,0,2,0);
    }
    static async Task DragFile(IntPtr source,Point a,IntPtr target,Point b){
        if(!Hit(target,b))throw new Exception("Drop target unavailable");
        // OLE runs a modal loop on its source thread. Send input from a worker.
        await GoTo(source,a).ConfigureAwait(false);
        mouse_event(2,0,0,0,0);
        try{
            await Task.Delay(95);
            for(int i=1;i<=14;++i){
                var p=new Point(a.X+(b.X-a.X)*i/14,a.Y+(b.Y-a.Y)*i/14);
                SetCursorPos(p.X,p.Y);
                await Task.Delay(26);
                if(Cursor.Position!=p)throw new Exception("Cursor busy");
            }
            await Task.Delay(185);
            if(!Hit(target,b)||Cursor.Position!=b)throw new Exception("Target changed");
        }catch{
            SetCursorPos(a.X,a.Y);await Task.Delay(90);throw;
        }finally{mouse_event(4,0,0,0,0);}
        await Task.Delay(820);
    }
    async Task Interact(){
        if(mode=="desktop"){
            TopMost=false;Activate();await Task.Delay(350);
            var pt=At(140,140);
            Check(!Hit(box,pt),"ordinary window covers box");
            WinD();
            bool exposed=false;
            try{
                await Task.Delay(1050);
                exposed=Hit(box,pt);
                Console.WriteLine("desktop "+ClassOf(GetForegroundWindow())+" hit "+ClassOf(WindowFromPoint(pt)));
            }finally{
                if(ClassOf(GetForegroundWindow()) is "WorkerW" or "Progman")WinD();
                await Task.Delay(650);
            }
            Check(exposed,"Win+D exposes box");
            Check((GetWindowLongW(box,-20)&8)==0 && !Hit(box,pt),"ordinary layer restored");
            return;
        }
        if(mode=="drag"){
            TopMost=false;Activate();await Task.Delay(300);
            var files=new[]{picture,sample,folder};
            MouseDown+=(_,e)=>{
                if(e.Button!=MouseButtons.Left)return;
                var data=new DataObject(DataFormats.FileDrop,files);
                DoDragDrop(data,DragDropEffects.Copy|DragDropEffects.Link|DragDropEffects.Move);
            };
            await DragFile(Handle,new(Left+60,Top+250),box,At(55,49));
            Check(Paths().SequenceEqual(files),"OLE multi-file drop with image");
            await DragFile(box,At(55,49),box,At(220,49));
            Check(Paths().SequenceEqual(new[]{sample,folder,picture}),"OLE reorder");
            await DragFile(box,At(220,49),Handle,new(Left+60,Top+250));
            Check(Paths().Length==3 && File.ReadAllText(sample)=="MagBox","cancelled drag preserves reference");
            GetWindowRect(box,out var old);
            await DragFile(box,At(132,11),box,At(158,11));
            GetWindowRect(box,out var moved);
            Check(moved.X>old.X,"move box by blank area");
            await DragFile(box,At(277,145),box,At(242,145));
            GetWindowRect(box,out var small);
            Check(small.Right-small.X<moved.Right-moved.X,"resize");
            return;
        }
        if(mode!="explorer"&&mode!="edge")throw new Exception("Unknown mode");
        Hide();
        var area=Screen.PrimaryScreen!.WorkingArea;
        SetWindowPos(box,-1,area.Left+20,area.Top+95,0,0,0x11);
        string nonce=Path.GetFileName(folder);
        if(mode=="edge"){
            string page=folder+".html";
            File.WriteAllText(page,"<!doctype html><meta charset=utf-8><title>"+nonce+"</title><input type=file style='position:fixed;inset:0;width:100%;height:100%' onchange=\"document.title='received-'+this.files[0].name+'-'+this.files[0].size\">");
            var info=new ProcessStartInfo(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),"Microsoft/Edge/Application/msedge.exe"));
            info.ArgumentList.Add("--user-data-dir="+Path.Combine(root,"EdgeTest"));
            info.ArgumentList.Add("--no-first-run");info.ArgumentList.Add("--disable-background-networking");
            info.ArgumentList.Add("--no-default-browser-check");info.ArgumentList.Add("--app="+new Uri(page).AbsoluteUri);
            Process.Start(info)?.Dispose();
        }else await Tap(box,At(140,45));
        IntPtr dest=0;
        for(int i=0;i<60&&dest==0;i++){
            dest=Find(h=>Caption(h).StartsWith(nonce,StringComparison.Ordinal));await Task.Delay(175);
        }
        Check(dest!=0,"dedicated "+mode+" test target");
        try{
            int left=area.Left+(int)(330*scale),width=Math.Min(960,area.Right-left-20),height=Math.Min(area.Height-80,780);
            SetWindowPos(dest,mode=="edge"?-1:0,left,area.Top+40,width,height,0x40);await Task.Delay(1350);
            Point point=default;
            for(int attempt=0;attempt<12;++attempt){
                GetWindowRect(dest,out var destRect);
                foreach(int col in new[]{75,10,90,50,25}){
                    foreach(int row in new[]{67,86,38,52}){
                        point=new(destRect.X+(destRect.Right-destRect.X)*col/100,destRect.Y+(destRect.Bottom-destRect.Y)*row/100);
                        if(Hit(dest,point))break;
                    }
                    if(Hit(dest,point))break;
                }
                if(Hit(dest,point))break;
                await Task.Delay(150);
            }
            Console.WriteLine($"target {ClassOf(dest)} hit {ClassOf(WindowFromPoint(point))} {point}");
            await DragFile(box,At(55,48),dest,point);
            if(mode=="edge")Check(Caption(dest).StartsWith("received-样例.txt-6",StringComparison.Ordinal),"Edge input received name and byte count");
            else Check(File.ReadAllText(Path.Combine(folder,"样例.txt"))=="MagBox","Explorer received correct copy");
            Check(Paths().SequenceEqual(new[]{sample,folder})&&File.ReadAllText(sample)=="MagBox","original & reference preserved");
        }finally{
            var title=Caption(dest);
            if(title.StartsWith(nonce,StringComparison.Ordinal)||title.StartsWith("received-样例.txt-6",StringComparison.Ordinal))PostMessage(dest,0x10,0,0);
        }
    }
}
