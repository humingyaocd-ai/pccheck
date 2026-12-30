static I prompt(S caption,W *line,U size) {
    console((U)-11,caption);
    U count=0;
    if(!ReadConsoleW(GetStdHandle((U)-10),line,size-1,&count,0) || !count || line[count-1]!='\n') return 0;
    while(count && (line[count-1]=='\r' || line[count-1]=='\n')) count--;
    line[count]=0;return 1;
}
static I interactive(Options *o) {
    W op[16],p[24];W *dest=o->command,*folder=dest+261,*name=folder+261;
    if(!shared_path(dest,260,S_("Reports"))) {console((U)-12,S_("请将工具复制到可用的本地目录。"));ExitProcess(2);}
    if(!prompt(S_("\r\n电脑基础信息核查软件 2.5.2  胡明尧\r\n1 基础与安全配置  2 读取 check.txt  3 文件搜索  4 指定端口  5 自定义名称和目录  6 启用 PowerShell 查询服务器角色并采集（仅本次）\r\n7 自检  8 单文件 SHA-256  9 手动专项  A 查看上次报告路径  0 退出\r\n请选择 > "),op,16)) ExitProcess(1);
    o->output=dest;
    if(same(op,S_("0"))) ExitProcess(0);
    if(same(op,S_("7"))){
        W msg[750];selfcheck(dest,msg,750);console((U)-11,msg);return 2;
    }
    if(same(op,S_("8"))){
        W hex[65];
        if(prompt(S_("将读取文件全文，输入本地文件绝对路径 > "),folder,260))
            console((U)-11,fingerprint(folder,hex)?hex:S_("校验失败"));
        return 2;
    }
    if(same(op,S_("9"))){
        W *q=folder;
        return prompt(S_("输入单个关键词 > "),q,MAX_NAME+3) && prepare_audit(&o->request,q,FIND_ALL);
    }
    if(same(op,S_("A")) || same(op,S_("a")))return 3;
    if(same(op,S_("1"))) return 1;
    if(same(op,S_("6"))) {allow_roles=1;return 1;}
    if(same(op,S_("2"))) {
        W *buf=alloc((TERM_INPUT_LIMIT+1)*sizeof(W));
        I ok=buf && read_list(0,buf,TERM_INPUT_LIMIT+1) && prepare_audit(&o->request,buf,FIND_ALL);
        release(buf);return ok;
    }
    if(same(op,S_("3"))) {
        o->folder=folder;
        return prompt(S_("按 files.txt 搜索。输入本地目录，如 D:\\Data > "),folder,260) && *folder;
    }
    if(same(op,S_("4"))) return prompt(S_("端口 > "),p,24) && parse_port(p,&o->port);
    if(!same(op,S_("5")) || !prompt(S_("计算机识别名 > "),name,MAX_NAME+3) || length(name)>MAX_NAME) return 0;
    o->name=name;
    return prompt(S_("已有本地报告目录 > "),dest,260) && *dest;
}
