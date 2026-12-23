using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using System.Text.Json;
using System.Text;
using System.Windows.Forms;

sealed partial class Smoke {
    [DllImport("user32")] static extern IntPtr GetDlgItem(IntPtr dlg,int id);
    [DllImport("user32")] static extern bool IsWindowEnabled(IntPtr h);
    [DllImport("user32",EntryPoint="SendMessageW",CharSet=CharSet.Unicode)] static extern IntPtr TextMessage(IntPtr h,int msg,IntPtr wp,string text);
    static void SetDlgItemText(IntPtr dlg,int id,string text){
        if(TextMessage(GetDlgItem(dlg,id),0xC,0,text)==0)throw new Exception("Edit refused text");
    }
    [DllImport("user32")] static extern short GetAsyncKeyState(int key);
    IntPtr ByName(string title)=>Find(h=>{
        GetWindowThreadProcessId(h,out int pid);
        return pid==child!.Id && ClassOf(h)=="MagBox.Native" && Caption(h)==title;
    });
    async Task NameBox(bool create,string name,bool show,bool cancel=false){
        PostMessage(box,0x111,create?20:21,0);
        var dialog=await WaitFor("#32770");await Task.Delay(180);
        Check(Caption(dialog)==(create?"新建文件盒":"重命名文件盒"),"name dialog caption");
        if(create){
            SetDlgItemText(dialog,1001,"    ");
            Check(!IsWindowEnabled(GetDlgItem(dialog,1)),"reject whitespace");
            SetDlgItemText(dialog,1001,Caption(box));
            Check(!IsWindowEnabled(GetDlgItem(dialog,1)),"reject duplicate");
        }
        SetDlgItemText(dialog,1001,name);
        SendMessage(GetDlgItem(dialog,1002),0xf1,show?1:0,0);
        if(!create&&!cancel&&name.Contains("学习")){await Task.Delay(130);Shot(dialog,"rename",16);}
        if(create&&!cancel){await Task.Delay(130);Shot(dialog,"create",16);}
        PostMessage(dialog,0x111,cancel?2:1,0);
        await Task.Delay(500);
    }
    void PairShot(IntPtr right){
        GetWindowRect(box,out var first);
        GetWindowRect(right,out var second);
        int x=Math.Min(first.X,second.X)-22,y=Math.Min(first.Y,second.Y)-22;
        int width=Math.Max(first.Right,second.Right)-x+22,height=Math.Max(first.Bottom,second.Bottom)-y+22;
        if(!Bounds.Contains(new Rectangle(x,y,width,height))||!Hit(Handle,new Point(x,y))
            ||!Hit(box,At(140,140))||!Hit(right,new Point(second.X+100,second.Y+100)))
            throw new Exception("test desktop is covered");
        using var image=new Bitmap(width,height);
        using var g=Graphics.FromImage(image);
        g.CopyFromScreen(x,y,0,0,image.Size);
        image.Save("docs/boxes.png",System.Drawing.Imaging.ImageFormat.Png);
    }
    void SeedGallery(){
        object Named(string name,int dx,string[] paths)=>new{
            Name=name,ShowName=true,Paths=paths,X=(int)(Left+Width/2+scale*dx),Y=(int)(Top+Height/2-scale*140),
            Theme=1,Width=280,Height=280,Pinned=true,Size=44,Names=true
        };
        var left=Named("学习资料",-288,new[]{Path.GetFullPath("tests"),Path.GetFullPath("使用说明.txt"),exe,
            Path.GetFullPath("docs"),Path.GetFullPath("测试报告.md"),@"C:\Windows\System32\notepad.exe"});
        var right=Named("图片素材",8,new[]{picture,@"C:\Windows\Web\Wallpaper\ThemeC\img29.jpg",
            @"C:\Windows\Web\Wallpaper\ThemeC\img30.jpg",@"C:\Windows\Web\Wallpaper\ThemeB\img24.jpg",
            @"C:\Windows\Web\Wallpaper\ThemeB\img25.jpg",@"C:\Windows\Web\Wallpaper\ThemeB\img26.jpg"});
        File.WriteAllText(multi,JsonSerializer.Serialize(new{Version=1,Boxes=new[]{left,right}}));
    }
    async Task Gallery(){
        box=ByName("学习资料");var other=ByName("图片素材");
        Check(box!=0&&other!=0,"two configured boxes");
        PostMessage(box,0x2a3,0,0);PostMessage(other,0x2a3,0,0);
        await Task.Delay(500);
        PairShot(other);
        child!.Refresh();
        Console.WriteLine($"two boxes WS {child.WorkingSet64/1048576d:F1} MiB, private {child.PrivateMemorySize64/1048576d:F1} MiB");
        async Task<IntPtr> Context(IntPtr h,int x,int y){
            PostMessage(h,0x205,0,Pack(new Point((int)((12+x)*scale),(int)((12+y)*scale))));
            var popup=await WaitFor("MagBox.Menu");
            await Task.Delay(140);
            GetWindowRect(popup,out var r);
            if(!Bounds.Contains(Rectangle.FromLTRB(r.X,r.Y,r.Right,r.Bottom))){
                SetWindowPos(popup,-1,Left+(Width-r.Right+r.X)/2,Top+(Height-r.Bottom+r.Y)/2,0,0,0x11);
                await Task.Delay(120);
            }
            return popup;
        }
        async Task Keys(IntPtr h,params int[] keys){
            foreach(int k in keys)PostMessage(h,0x100,k,0);
            await Task.Delay(250);
        }
        var menu=await Context(box,138,10);
        await Keys(menu,36,40,40,40);
        Shot(menu,"menu");
        await Keys(menu,13);
        var dialog=await WaitFor("#32770");
        Check(Caption(dialog)=="重命名文件盒","keyboard to rename");
        SetDlgItemText(dialog,1001,"图片素材");await Task.Delay(180);Shot(dialog,"duplicate",16);
        Check(!IsWindowEnabled(GetDlgItem(dialog,1)),"blocked duplicate rename");
        await Keys(GetDlgItem(dialog,1001),27);
        Check(!IsWindowVisible(dialog),"Escape cancels rename");
        menu=await Context(other,55,58);
        await Keys(menu,36);Shot(menu,"menu-image");
        await Keys(menu,13);await Task.Delay(500);
        menu=await Context(other,55,58);await Keys(menu,36,13);
        menu=await Context(box,138,10);
        GetWindowRect(menu,out var mr);
        await Input(menu,new Point(mr.X+(int)(80*scale),mr.Y+(int)((12+7+6*32+22+16)*scale)));
        await Task.Delay(500);
        Check(!States()[0].GetProperty("ShowName").GetBoolean(),"click toggles label");
        PostMessage(box,0x8008,1,0x205);
        menu=await WaitFor("MagBox.Menu");
        GetWindowRect(menu,out var tr);
        SetWindowPos(menu,-1,Left+(Width-tr.Right+tr.X)/2,Top+(Height-tr.Bottom+tr.Y)/2,0,0,0x11);
        await Task.Delay(180);await Keys(menu,36,40,40);Shot(menu,"menu-tray");
        await Keys(menu,13);
        Check(!IsWindowVisible(menu),"tray keyboard selection closes menu");
        Check(Hit(other,At(430,140)),"tray selects second box");
        await Options();
        menu=await Context(box,138,10);
        await Keys(menu,36,40,40,40);
        Shot(menu,"menu-dark");
        await Keys(menu,13);
        dialog=await WaitFor("#32770");
        SetDlgItemText(dialog,1001,"学习计划");await Task.Delay(250);
        Shot(dialog,"rename-dark",16);
        var edit=GetDlgItem(dialog,1001);
        SendMessage(edit,0xb1,0,-1);
        PostMessage(edit,0x7b,edit,-1);
        menu=await WaitFor("MagBox.Menu");await Task.Delay(180);
        Shot(menu,"menu-edit");
        await Keys(menu,27);
        var toggle=GetDlgItem(dialog,1002);
        GetWindowRect(toggle,out var sr);
        await Input(toggle,new Point(sr.Right-22,(sr.Y+sr.Bottom)/2));
        Check(SendMessage(toggle,0xf0,0,0)==1,"click custom switch");
        await Keys(edit,13);
        Check(ByName("学习计划")!=0,"edit menu Escape then Enter saves");
        menu=await Context(box,140,10);
        PostMessage(menu,0x201,1,Pack(new Point(1,1)));await Task.Delay(150);
        Check(!IsWindowVisible(menu),"outside click cancels");
        const string longName="课程资料 & 航空航天工程专业课程笔记与设计资料归档合集第一册";
        await NameBox(false,longName,true);
        Check(ByName(longName)==box,"long box name with &");
        menu=await Context(box,138,10);
        GetWindowRect(menu,out var wide);
        Check(wide.Right-wide.X>320*scale,"menu widens to fit long name");
        await Keys(menu,27);
        PostMessage(box,0x111,23,0);
        dialog=await WaitFor("#32770");
        await Task.Delay(150);
        GetWindowRect(dialog,out var wideDlg);
        Check(wideDlg.Right-wideDlg.X>400*scale,"delete prompt shows full name");
        await Keys(GetDlgItem(dialog,2),27);
    }
    async Task Multi(string[] files){
        var old=File.ReadAllBytes(config);
        Check(States().GetArrayLength()==1&&Paths().SequenceEqual(files),"migration");
        await NameBox(false,"  学习资料  ",true);
        Check(Caption(box)=="学习资料","rename, trim and title");
        await NameBox(true,"图片素材",true);
        var other=ByName("图片素材");
        Check(other!=0&&box!=other&&States().GetArrayLength()==2,"two named windows under one PID");
        Check(States()[1].GetProperty("ShowName").GetBoolean(),"visible label");
        GetWindowRect(other,out var r);GetWindowRect(box,out var first);
        Check(first.Right-12<=r.X+12 || r.Bottom<=first.Y+24 || first.Bottom<=r.Y+24 || r.Right-12<=first.X+12,"new window placed next to first");
        if(mode=="cross"){
            Point To(int x,int y)=>new(r.X+(int)((x+12)*scale),r.Y+(int)((y+12)*scale));
            await DragFile(box,At(55,60),other,To(55,60));
            Check(Paths().SequenceEqual(files.Skip(1))&&Paths(1).SequenceEqual(files.Take(1)),"move reference between boxes");
            if(GetAsyncKeyState(0x11)<0)throw new Exception("keyboard busy");
            keybd_event(0x11,0,0,0);
            try{await DragFile(box,At(140,60),other,To(142,60));}
            finally{keybd_event(0x11,0,2,0);}
            Check(Paths().SequenceEqual(files.Skip(1))&&Paths(1).SequenceEqual(new[]{picture,files[2]}),"Ctrl copies reference");
            await DragFile(box,At(140,60),other,To(142,60));
            Check(Paths().Length==files.Length-1&&Paths(1).Length==2,"duplicate drop preserves both");
            await Task.Delay(300);
            PostMessage(other,0x2a3,0,0);await Task.Delay(180);
            return;
        }
        await NameBox(false,"不保存",false,true);
        Check(Caption(box)=="学习资料","cancel rename");
        PostMessage(box,0x111,22,0);await Task.Delay(680);
        Check(!States()[0].GetProperty("ShowName").GetBoolean()&&States()[1].GetProperty("ShowName").GetBoolean(),"per-box label visibility");
        box=other;await Options();
        Check(States()[0].GetProperty("Theme").GetInt32()==1&&States()[1].GetProperty("Theme").GetInt32()==2,"independent appearance");
        PostMessage(box,0x10,0,0);
        Check(child!.WaitForExit(3500)&&child.ExitCode==0,"clean exit from secondary window");
        child.Dispose();box=0;child=Launch();await WaitFor("MagBox.Native");await Task.Delay(820);
        box=ByName("学习资料");other=ByName("图片素材");
        Check(box!=0&&other!=0&&Paths().SequenceEqual(files),"restore both named windows");
        GetWindowRect(other,out var after);
        Check(after.X==r.X&&after.Y==r.Y,"secondary coordinates restored");
        var parent=box;
        PostMessage(parent,0x111,23,0);
        var dlg=await WaitFor("#32770");
        await Task.Delay(180);Shot(dlg,"delete",16);
        Check(Caption(dlg)=="删除文件盒","deletion asks for confirmation");
        Check(((long)SendMessage(dlg,0x400,0,0)&65535)==2,"default action is cancel");
        PostMessage(GetDlgItem(dlg,2),0x100,13,0);await Task.Delay(230);
        Check(!IsWindowVisible(dlg),"Enter dismisses delete confirmation by default");
        Check(States().GetArrayLength()==2,"cancel delete");
        PostMessage(parent,0x111,23,0);dlg=await WaitFor("#32770");
        PostMessage(dlg,0x111,1,0);await Task.Delay(610);box=other;
        Check(States().GetArrayLength()==1&&ByName("学习资料")==0&&IsWindowVisible(other),"delete primary, retain secondary");
        Check(File.ReadAllText(sample)=="MagBox"&&File.ReadAllBytes(config).SequenceEqual(old),"original and legacy config untouched");
        PostMessage(other,0x111,23,0);await Task.Delay(240);
        Check(States().GetArrayLength()==1&&IsWindowVisible(other),"cannot delete last box");
        await NameBox(false,"常用 & 资料",true);
        Check(States()[0].GetProperty("Name").GetString()=="常用 & 资料","save after primary handoff");
    }
}
