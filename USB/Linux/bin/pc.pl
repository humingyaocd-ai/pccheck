use 5.016;
use strict;
use warnings;
use utf8;
use Fcntl qw(:DEFAULT :mode);
use POSIX qw(strftime uname);
use Cwd qw(getcwd);
binmode STDOUT,':utf8'; binmode STDERR,':utf8'; $|=1;
my ($sys,$host,$kernel,$ver,$arch)=uname();
my $mode=shift||'start'; my $cancel=0;
my ($base,$dir,$id)=(getcwd(),'Reports',$host);
$base=~s{/Linux$}{};
chdir $base or die "无法进入工具包目录\n";
my $origpath=$ENV{PCCHECK_SAVED_PATH} // $ENV{PATH};
my @s; my %warn; my @mount; my $when; my $kind; my $total=0;
my $result=0;
my $use_file_index = ($ENV{PCCHECK_USE_INDEX} // '0') eq '1' ? 1 : 0;
my $low_impact = ($ENV{PCCHECK_LOW_IMPACT} // '0') eq '1' ? 1 : 0;
my $O_NOATIME = eval { Fcntl::O_NOATIME() } // (($sys eq 'Linux' && $arch =~ /^(?:x86_64|i[3-6]86|aarch64|loongarch64|riscv64)$/) ? 0x40000 : 0);
my $search_target = $ENV{PCCHECK_SEARCH_TARGET} // 'files';
my @raw_env_excludes = grep { length } split /:/, ($ENV{PCCHECK_EXCLUDE} // '');
my @search_excludes;
my $env_excludes_loaded = 0;
my %file_index; # root => { ts => epoch, entries => [ [name,path,is_dir,size,mtime,mode,uid], ... ] }
sub open_ro {
 my($path,$flags)=@_;
 my $f;
 if($O_NOATIME){
  return $f if sysopen($f,$path,$flags|$O_NOATIME);
 }
 return $f if sysopen($f,$path,$flags);
 return undef;
}
sub dec { my $x=shift//''; return $x if utf8::is_utf8($x); utf8::decode($x) or $x=~s/[\x80-\xff]/?/g; $x }
sub bytes {my $v=shift;utf8::encode($v) if utf8::is_utf8($v);$v}
sub clean {my $x=dec(shift);$x=~s/[\x00-\x1f\x7f-\x9f\x{fffe}\x{ffff}\x{200e}\x{200f}\x{202a}-\x{202e}\x{2066}-\x{2069}]/ /g; $x}
sub sayx {print clean(join('',@_)),"\n"}
sub ask {print shift;my $x=<STDIN>;exit 0 unless defined $x; $x=~s/^\s+|\s+$//g;clean($x)}
sub issue {$warn{$_[0]}++}
sub sheet {my ($n,@h)=@_; my $x=[$n,[\@h]];push @s,$x; $x->[1]}
sub row {my $r=shift; my $lim=($kind eq '文件')?200000:20000; my $tlim=($kind eq '文件')?250000:120000; if(@$r>$lim||$total>=$tlim){issue('已达记录上限，明细不完整');return}push @$r,[map {my $v=clean($_);if(length($v)>2048){issue('超长字段已截断');$v=substr($v,0,2046).'…'}$v} @_];++$total}
sub raw {
 my($p,$lim)=@_;my $txt='';
 my $list=($p eq 'check.txt'||$p eq 'files.txt'||$p eq 'baseline.txt')?1:0;
 my $f=open_ro(bytes($p),O_RDONLY|O_NONBLOCK|($list?O_NOFOLLOW:0)) or return '';
 return '' unless -f $f;
 return '' if $list && (-s $f // 0) > 65536;
 $lim||=($list?65536:1048576);
 while(length($txt)<$lim){my $n=sysread $f,my $b,65536;last unless $n;$txt.=$b}
 if(length($txt)>=$lim && !$list){issue('部分系统信息超过读取上限');$txt=substr($txt,0,$lim)}
 $txt=~s/\s+\z//; dec($txt)
}
sub stamp {strftime('%Y-%m-%d %H:%M:%S %z',localtime($_[0]//time))}
sub entries {opendir(my $d,bytes($_[0])) or return ();grep {!/^\.\.?$/} readdir $d}
sub inside {$_[0] eq $_[1] || $_[1] eq '/' || index($_[0],$_[1].'/')==0}
sub mounts {
 @mount=();
 open my $f,'<','/proc/self/mountinfo' or die "无法读取本地挂载信息\n";
 while(<$f>){my ($a,$b)=split / - /;my @x=split / /,$a;my ($fs,$dev)=split / /,$b;
 my $m=$x[4]; $m=~s/\\([0-7]{3})/chr(oct($1))/ge;
 my $ok=$fs=~/^(?:ext[234]|xfs|btrfs|vfat|exfat|ntfs3?|f2fs|jfs|reiserfs|hfsplus|ufs|iso9660|squashfs)$/ || ($fs eq 'fuseblk' && $dev=~m{^/dev/});
 $ok=1 if $m eq '/' && $fs=~/^(overlay|tmpfs|rootfs)$/;
 push @mount,[$m,$fs,$dev,$ok,$x[5]];
 }
 @mount=sort {length($b->[0])<=>length($a->[0])} @mount;
}
sub localfs {my $p=shift; for(@mount){return $_->[3] if inside($p,$_->[0])}0}
sub safe {
 my $p=bytes(shift);return if $p!~m{^/}||$p=~m{(?:^|/)\.\.?(?:/|$)|[\x00-\x1f]};
 $p=~s{/+}{/}g;$p=~s{/$}{} unless $p eq '/';
 my $v='';for(split m{/},$p){next unless length; $v.="/$_"; return if !localfs($v)||-l $v}
 return $p if localfs($p);return
}
sub outdir {
 mounts(); my $p=$dir eq 'Reports'?"$base/Reports":$dir;
 my $d=safe($p); return unless $d;
 if(!-e $d && $dir eq 'Reports'){mkdir $d,0700 or return}
 return unless -d $d && -w $d && !-l $d;
 return $d
}
sub cmd {
 my($name,@args)=@_;
 my ($p)=grep {-x $_ && -f _} map {"$_/$name"} qw(/usr/bin /usr/sbin /bin /sbin);
 return '' unless $p;
 my $out='';my $f;my $pid;
 local %ENV=(PATH=>'/usr/sbin:/usr/bin:/sbin:/bin',LC_ALL=>'C',HOME=>'/nonexistent',SYSTEMD_PAGER=>'cat',SYSTEMD_COLORS=>0);
 eval{
 $pid=open $f,'-|'; die unless defined $pid;
 if(!$pid){open STDERR,'>','/dev/null';chdir '/';exec {$p} $p,@args or POSIX::_exit(126)}
 local $SIG{ALRM}=sub{die "timeout"}; alarm 15;
 while(1){my $n=sysread $f,my $block,65536;die unless defined $n;last unless $n; $out.=$block;die if length($out)>16777216 || $cancel}
 close $f; alarm 0;$pid=0;die if $?;1
 } or do{alarm 0;if($pid){kill 'TERM',$pid;close $f}issue("$name 查询失败、超时或受限");return ''};
 dec($out)
}
sub basic {
 my $r=sheet('系统硬件',qw(项目 采集值));my $os=raw('/etc/os-release');my ($pretty)=$os=~/^PRETTY_NAME="?([^"\n]+)/m;
 my $cpu=raw('/proc/cpuinfo',8388608);my ($model)=$cpu=~/^(?:model name|Hardware|Model)\s*:\s*(.+)/mi;my $n=()=$cpu=~/^processor\s*:/mg;
 my $up=raw('/proc/uptime');my ($mem)=raw('/proc/meminfo')=~/MemTotal:\s*(.*)/;
 for my $a (['计算机名',$host],['系统',$pretty],['架构',$arch],['内核',$kernel],['处理器',$model],['逻辑处理器',$n],['内存',$mem],['运行秒数',int((split / /,$up)[0]||0)],['设备厂商',raw('/sys/class/dmi/id/sys_vendor')],['设备型号',raw('/sys/class/dmi/id/product_name')],['主板',raw('/sys/class/dmi/id/board_name')]){row($r,$a->[0],$a->[1]||'未读取')}
 my $disk=sheet('磁盘分区',qw(设备 扇区容量GiB 挂载点 文件系统));
 for my $d(sort +entries('/sys/class/block')){next if $d=~/^(loop|ram)/;my $sz=raw("/sys/class/block/$d/size");next unless $sz=~/^\d+$/;row($disk,$d,sprintf('%.2f',$sz/2097152),'','')}
 for(@mount){row($disk,$_->[2],'',$_->[0],$_->[1]) if $_->[3]}
 my $m=sheet('内核模块',qw(模块 大小字节 引用数 状态));for(split /\n/,raw('/proc/modules')){my @f=split;row($m,@f[0,1,2,4])}issue('内核模块未读取') if @$m==1;
 my $p=sheet('运行环境',qw(项目 路径));for(split /:/,$origpath){next if m{://|@};row($p,'PATH',$_)}
 for my $k(qw(JAVA_HOME CONDA_PREFIX VIRTUAL_ENV)){row($p,$k,$ENV{$k}) if ($ENV{$k}//'')=~m{^/}}
}
sub packages {
 my $r=sheet('已安装软件',qw(名称 版本 架构 来源 安装时间或说明));
 if(-f '/var/lib/dpkg/status'){
 open my $f,'<','/var/lib/dpkg/status' or do{issue('DPKG 读取受限');return};
 local $/="";while(<$f>){last if $cancel;next unless /^Status: \S+ \S+ installed$/m;
 my %v=/^(Package|Version|Architecture): (.+)$/mg;row($r,@v{qw(Package Version Architecture)},'DPKG','未登记')}
 }
 if(-d '/var/lib/rpm' || -d '/usr/lib/sysimage/rpm'){
 my $o=cmd('rpm','-qa','--qf',q{%{NAME}\t%{VERSION}-%{RELEASE}\t%{ARCH}\t%{INSTALLTIME}\n});
 issue('RPM 清单不可用') unless length $o;
 for(split /\n/,$o){my @v=split /\t/;row($r,@v[0..2],'RPM',($v[3]//'')=~/^\d+$/?stamp($v[3]):'未登记')}
 }
 issue('未读取到 DPKG 或 RPM 安装清单') if @$r==1;
 for my $path(qw(/opt /usr/local /var/lib/flatpak/app /var/lib/snapd/snaps)){
 next unless safe($path) && -d $path;
 for my $v(sort +entries($path)){row($r,$v,'','',$path,'目录线索，待核实')}
 }
}
sub network {
 my $r=sheet('网络配置',qw(网卡 状态 MAC IP及前缀));
 my $ip=cmd('ip','-o','addr','show');my %ips;
 for(split /\n/,$ip){push @{$ips{$1}},$2 if /^\d+:\s+([^@\s]+)\S*\s+inet6?\s+(\S+)/}
 issue('ip 接口未返回地址，已尝试读取 /proc，网卡关联可能不完整') unless $ip;
 my %cards=map {$_=>1} (entries('/sys/class/net'),keys %ips);
 for(split /\n/,raw('/proc/net/dev')){$cards{$1}=1 if /^\s*([^:\s]+):/}
 if(!$ip){
 my %ip4;my $fib=raw('/proc/net/fib_trie');
 while($fib=~/(\d+\.\d+\.\d+\.\d+)\s+\/32 host LOCAL/g){$ip4{$1}=1}
 for(sort keys %ip4){row($r,'本机地址（网卡未确认）','','',$_)}
 for(split /\n/,raw('/proc/net/if_inet6')){my @a=split;next unless @a>=6;push @{$ips{$a[5]}},join(':',$a[0]=~/(....)/g).'/'.hex($a[2])}
 }
 for my $d(sort keys %cards){row($r,$d,raw("/sys/class/net/$d/operstate"),raw("/sys/class/net/$d/address"),join(' ',@{$ips{$d}||[]}))}
 my $t=sheet('路由与DNS',qw(类型 配置));for(split /\n/,raw('/etc/resolv.conf')){row($t,'DNS',$1) if /^\s*nameserver\s+(\S+)/}
 if(!$ip){for(split /\n/,raw('/proc/net/route')){my @f=split;next unless @f>=8 && $f[1]=~/^[a-f0-9]{8}$/i;my @a=map {join('.',unpack('C4',pack('V',hex($_))))} @f[1,2,7];row($t,'IPv4',"$f[0] 目标 $a[0] 网关 $a[1] 掩码 $a[2]")}}
 for my $v ('-4','-6'){for(split /\n/,cmd('ip',$v,'route','show')){row($t,"IP$v",$_)}}
}
sub ports {
 my $port=shift;my $r=sheet('端口状态',qw(端口 协议 本机地址 状态 PID及程序));
 my $out=cmd('ss','-H','-lntup');my %seen;
 for(split /\n/,$out){my @x=split ' ',$_,7;next unless @x>=6 && $x[4]=~/^(.*):(\d+)$/;
 my ($addr,$p)=($1,$2);next if $port && $port!=$p;
 my @proc=($x[6]//'')=~/"([^"]+)",pid=(\d+)/g;my @label;
 while(@proc){my ($a,$b)=splice @proc,0,2;push @label,"$b ($a)"}
 $seen{$p}=1;row($r,$p,$x[0],$addr,$x[1],join(', ',@label)||'未取得，可能受权限限制');
 }
 if(!$out){
 issue('ss 无返回，改查 /proc，进程归属待核实');
 for my $proto(qw(tcp tcp6 udp udp6)){
 for(split /\n/,raw("/proc/net/$proto",4194304)){
 my @v=split ' '; next unless @v>=10 && $v[3] eq ($proto=~/tcp/?'0A':'07');
 next unless $v[1]=~/^([0-9A-F]{8,32}):([0-9A-F]{4})$/i;
 my ($addr,$p)=($1,hex($2));next if $port && $port!=$p;
 my $packed=join('',map {pack('V',hex($_))} $addr=~/(.{8})/g);
 my $text=length($packed)==4?join('.',unpack('C4',$packed)):join(':',map {sprintf('%x',$_)} unpack('n8',$packed));
 row($r,$p,$proto,$text,$proto=~/tcp/?'监听':'已绑定','待核实');$seen{$p}=1
 }}}
 
 for my $p($port?($port):qw(21 22 23 53 80 111 443 445 1521 2049 3306 5432 5900 6379 8080 9200 27017)){
 row($r,$p,'TCP/UDP','',$out?'本次未见监听或绑定':'待核实','') unless $seen{$p}}
 if($port){for(@$r){sayx(join('  ',@$_))}}
}
sub tasks {
 my $u=sheet('本地账号',qw(账号 UID GID 登录Shell));my %user;
 for(split /\n/,raw('/etc/passwd')){my @x=split /:/;next unless @x>=7;$user{$x[2]}=$x[0];row($u,@x[0,2,3,6])}
 my $r=sheet('运行进程',qw(PID 进程 运行用户 程序路径));
 for my $pid(grep {/^\d+$/} entries('/proc')){last if $cancel;my $path="/proc/$pid";my ($uid)=raw("$path/status")=~/^Uid:\s+(\d+)/m;next unless defined $uid;row($r,$pid,raw("$path/comm"),$user{$uid}//$uid,readlink("$path/exe")//'待核实')}
 my $t=sheet('服务与定时器',qw(名称 当前状态 启动设置));my %units;
 if(-d '/run/systemd/system'){
 for(split /\n/,cmd('systemctl','list-units','--all','--no-pager','--plain','--no-legend')){$units{$1}[0]="$2 $3" if /^\s*(\S+\.(?:service|timer))\s+\S+\s+(\S+)\s+(\S+)/}
 for(split /\n/,cmd('systemctl','list-unit-files','--no-pager','--no-legend')){$units{$1}[1]=$2 if /^\s*(\S+\.(?:service|timer))\s+(\S+)/}
 }
 if(!keys %units){issue('服务运行状态未读取，仅列本地文件线索');for my $p(qw(/etc/systemd/system /usr/lib/systemd/system /lib/systemd/system /etc/init.d)){for(entries($p)){next unless /\.(service|timer)$/||$p eq '/etc/init.d';$units{$_}=['待核实',$p]}}}
 for(sort keys %units){row($t,$_,$units{$_}[0]//'未取得',$units{$_}[1]//'未取得')}
 my $c=sheet('安全配置',qw(项目 记录 来源或限制));
 for my $pair(['SELinux','/sys/fs/selinux/enforce'],['AppArmor','/sys/module/apparmor/parameters/enabled']){row($c,$pair->[0],raw($pair->[1])||(-r $pair->[1]?'0':'未读取'),$pair->[1])}
 my $ssh=raw('/etc/ssh/sshd_config');row($c,'SSH','未读取','主配置不存在或无权限') unless $ssh;
 for(split /\n/,$ssh){last if /^\s*Match\s/i;row($c,$1,$2,'SSH 主配置，未展开 Include 或默认值') if /^\s*(Port|PermitRootLogin|PasswordAuthentication|PubkeyAuthentication|PermitEmptyPasswords|MaxAuthTries|ClientAliveInterval)\s+(\S+)/i}
 for my $k(qw(firewalld nftables ufw auditd docker containerd podman)){row($c,$k,$units{"$k.service"}[0]//'未取得','仅服务状态，不能判定规则或容器实例')}
 my $gr=sheet('管理组登记',qw(组名 登记成员 说明));
 for(split /\n/,raw('/etc/group')){my @v=split /:/;next unless $v[0]=~/^(wheel|sudo|adm|root)$/;row($gr,$v[0],$v[3]//'','仅本地组登记，非实际权限判定')}
 my $h=sheet('Hosts配置',qw(地址 映射名称));
 for(split /\n/,raw('/etc/hosts')){s/#.*//;row($h,$1,$2) if /^\s*([0-9a-fA-F:.]+)\s+(.+)/}
 for my $key(qw(http_proxy https_proxy HTTP_PROXY HTTPS_PROXY)){row($c,$key,exists $ENV{$key}?'已设置':'未设置','当前环境，不读取代理凭据')}
 for my $a(qw(/etc/exports /etc/samba/smb.conf /etc/ssh/sshd_config)){row($c,$a,-f $a?'存在':'未确认','文件存在不代表启用')}
 for my $x(entries('/etc/cron.d')){row($c,'计划任务文件',$x,'/etc/cron.d')}
}
sub inventory {
 for my $pair(['系统、硬件及环境',\&basic],['已安装软件',\&packages],['网卡及路由',\&network],['账号、进程、服务及配置',\&tasks],['本机端口',\&ports]){
 last if $cancel;sayx("正在读取 ",$pair->[0]);$pair->[1]->()}
}
sub terms {
 my $input=shift;my @k;my %seen;
 for(split /\n/,$input){s/^\x{feff}//;s/^\s+|\s+$//g;next if /^#/||!length;die "每项限 255 个字符\n" if length>255;push @k,$_ unless $seen{lc $_}++}
 die "请在 check.txt 填写 1 至 24 个关键词，每行一个。\n" unless @k && @k<=24;@k
}
sub manual {sayx('每行一个目标，空行结束');my $txt='';while(length(my $line=ask('> '))){$txt.="$line\n"}terms($txt)}
sub audit {
 my @keys=@_;my $scope=$mode eq 'start'?ask('范围 1 全部（默认） 2 软件 3 进程 4 服务 5 环境 > '):'';
 my $filter=({'2'=>'已安装软件','3'=>'运行进程','4'=>'服务与定时器','5'=>'运行环境'})->{$scope};
 if($filter){ if($scope eq '2'){packages()}elsif($scope eq '5'){basic()}else{tasks()} @s=grep {$_->[0] eq $filter} @s }
 else{inventory()}
 my @src=@s;@s=();$total=0;
 my $sum=sheet('专项排查',qw(关键词 命中记录数 说明));my $det=sheet('命中明细',qw(关键词 来源 记录及字段));
 for my $k(@keys){last if $cancel;my $n=0;
 for my $a(@src){my ($name,$data)=@$a;for my $i(1..$#$data){my $v=$data->[$i];next unless grep {index(lc($_),lc($k))>=0} @$v;
 ++$n;row($det,$k,$name,join(' | ',map {$data->[0][$_].'='.$v->[$_]} 0..$#$v))}}
 my $note=$n?'存在相关线索，请复核':keys(%warn)?'待核实，部分来源未取得':'已读取范围内未命中';row($sum,$k,$n,$note);sayx("$k   $n 条   $note")}
}
sub load_env_excludes {
 return if $env_excludes_loaded;
 $env_excludes_loaded = 1;
 for my $raw_ex (@raw_env_excludes) {
  my $se = safe($raw_ex);
  push @search_excludes, $se if defined $se;
 }
}
sub is_excluded_path {
 my $p=shift;
 for my $ex(@search_excludes){
  my $c=$ex; $c=~s{/$}{} unless $c eq '/';
  return 1 if inside($p,$c);
 }
 return 0;
}
sub refresh_index_dir {
 mounts();
 my $dir=safe(shift); return 0 unless defined $dir && -d $dir;
 my $target_root;
 for my $rk(keys %file_index){ if(inside($dir,$rk)){ $target_root=$rk; last } }
 return 0 unless defined $target_root;
 my $idx=$file_index{$target_root};
 $idx->{entries}=[ grep { !inside($_->[1],$dir) } @{$idx->{entries}} ];
 my %boundary=map {$_->[0]=>1} @mount;
 my @stack=($dir);
 while(@stack && !$cancel){
  my $d=pop @stack; my $dh; next if -l $d || !opendir($dh,$d);
  while(defined(my $f=readdir $dh)){
   last if $cancel; next if $f eq '.'||$f eq '..';
   my $path=($d eq '/'?'':$d)."/$f";
   next if $boundary{$path}||$path=~m{^/(proc|sys|dev|run)(/|$)};
   my @st=lstat $path; next unless @st;
   my $name=dec($f);
   if(S_ISDIR($st[2])){
    push @{$idx->{entries}},[$name,$path,1,0,$st[9],$st[2]&07777,$st[4]] if @{$idx->{entries}}<500000;
    push @stack,$path if @{$idx->{entries}}<500000;
   } elsif(S_ISREG($st[2])){
    push @{$idx->{entries}},[$name,$path,0,$st[7],$st[9],$st[2]&07777,$st[4]] if @{$idx->{entries}}<500000;
   }
  }
 }
 $idx->{ts}=time;
 return 1;
}
sub search {
 my @k;
 if(ask('1 手动输入（默认）  2 读取 files.txt > ') eq '2'){
 die "请核对 files.txt\n" if -l 'files.txt'||!-f 'files.txt'||-s 'files.txt'>65536;
 @k=terms(raw('files.txt'))
 }else{@k=manual()}
 my @p=map {my $v=$_;$v=~s/\*+/*/g;my $q=quotemeta($v);$q=~s/\\\*/.*/g;$q=~s/\\\?/./g; /[*?]/ ? qr/^$q\z/is : qr/$q/i} @k;
 mounts();load_env_excludes();my @vol=grep {$_->[3]} @mount;
 sayx('输入目录绝对路径，或输入挂载点编号（多个用逗号分隔）');
 for(0..$#vol){sayx($_+1,'  ',$vol[$_][0])}
 my $input=ask('范围 > ');my @roots;
 if($input=~m{^/}){push @roots,$input}else{die "编号无效\n" unless $input=~/^\d+(,\d+)*$/;for(split /,/,$input){die "编号无效\n" if $_<1||$_>@vol;push @roots,$vol[$_-1][0]}}
 my %boundary=map {$_->[0]=>1} @mount;my %done;
 my $sum=sheet('搜索范围',qw(目录 已查对象 命中 跳过或排除 读取失败 搜索条件));
 my @file_rows;
 for(@roots){last if $cancel;my $root=safe($_);die "目录无效或不属于允许的本地文件系统\n" unless defined $root && -d $root;next if $done{$root}++;
 die "不搜索系统虚拟目录\n" if $root=~m{^/(proc|sys|dev|run)(/|$)};
 my ($n,$hits,$skip,$bad)=(0,0,0,0);
 my $from_cache=0;
 if($use_file_index && exists $file_index{$root}){
  $from_cache=1;
  my $idx=$file_index{$root};
  sayx("复用内存索引（建立于 ",stamp($idx->{ts})," · 非实时） ",$root);
  for my $e(@{$idx->{entries}}){
   last if $cancel;
   my ($name,$path,$is_dir,$sz,$mt,$md,$uid)=@$e;
   if(is_excluded_path($path)){$skip++;next}
   next if $is_dir && $search_target eq 'files';
   next if !$is_dir && $search_target eq 'dirs';
   ++$n;
   my $matched=0;for my $pat (@p){if($name=~$pat){$matched=1;last}}next unless $matched;
   sayx($path) if ++$hits<=10;
   push @file_rows,[$name,$path,$is_dir?'<文件夹>':$sz,stamp($mt),sprintf('%04o',$md),$uid] if @file_rows<200000;
  }
 } else {
  my @stack=($root);
  my @cache_entries;
  my $cache_cap=$low_impact?100000:500000;
  my $cache_ok=$use_file_index && !@search_excludes;
  while(@stack && !$cancel){my $d=pop @stack;my $dh;if(-l $d||!opendir($dh,$d)){$bad++;next}
  while(defined(my $f=readdir $dh)){last if $cancel;next if $f eq '.'||$f eq '..';my $path=($d eq '/'?'':$d)."/$f";
  if($boundary{$path}||$path=~m{^/(proc|sys|dev|run)(/|$)}||is_excluded_path($path)){$skip++;next}
  my @st=lstat $path;if(!@st){$bad++;next}
  my $name=dec($f);
  if(S_ISDIR($st[2])){
   push @cache_entries,[$name,$path,1,0,$st[9],$st[2]&07777,$st[4]] if $cache_ok && @cache_entries<$cache_cap;
   if($search_target eq 'dirs' || $search_target eq 'all'){
    ++$n;
    my $matched=0;for my $pat (@p){if($name=~$pat){$matched=1;last}}
    if($matched){sayx($path) if ++$hits<=10;push @file_rows,[$name,$path,'<文件夹>',stamp($st[9]),sprintf('%04o',$st[2]&07777),$st[4]] if @file_rows<200000}
   }
   push @stack,$path;next
  }
  if(!S_ISREG($st[2])){$skip++;next}
  push @cache_entries,[$name,$path,0,$st[7],$st[9],$st[2]&07777,$st[4]] if $cache_ok && @cache_entries<$cache_cap;
  if($low_impact){select undef,undef,undef,.015 unless ++$n%512}else{select undef,undef,undef,.008 unless ++$n%1024}
  next if $search_target eq 'dirs';
  my $matched=0;for my $pat (@p){if($name=~$pat){$matched=1;last}}next unless $matched;
  sayx($path) if ++$hits<=10;
  push @file_rows,[$name,$path,$st[7],stamp($st[9]),sprintf('%04o',$st[2]&07777),$st[4]] if @file_rows<200000;
  }}
  if($cache_ok && !$cancel && !$bad){ $file_index{$root}={ts=>time,entries=>\@cache_entries} }
 }
 my $cond=join(' | ',@k).($from_cache?' [快照复用]':'').($search_target ne 'files'?" [目标:$search_target]":'');
 row($sum,$root,$n,$hits,$skip,$bad,$cond);issue('目录或文件读取受限') if $bad;sayx("查阅 $n 个对象，命中 $hits 个")}
 my $chunk=50000;
 my $pages=@file_rows ? int((@file_rows+$chunk-1)/$chunk) : 1;
 for my $pi(0..$pages-1){
  my $title=$pi?'文件搜索 '.($pi+1):'文件搜索';
  my $r=sheet($title,qw(文件名称 完整路径 大小字节 修改时间 权限 所属UID));
  my $s0=$pi*$chunk; my $e0=$s0+$chunk-1; $e0=$#file_rows if $e0>$#file_rows;
  for my $idx($s0..$e0){ row($r,@{$file_rows[$idx]}) }
 }
}
my @crc=map {my $v=$_;for(1..8){$v=($v>>1)^(($v&1)?0xedb88320:0)}$v} 0..255;
my $has_deflate=eval{require IO::Compress::RawDeflate;1}?1:0;
sub xml {my $v=clean(shift);$v=~s/_([xX][0-9a-fA-F]{4}_)/_x005F_$1/g;$v=~s/&/&amp;/g;$v=~s/</&lt;/g;$v=~s/>/&gt;/g;$v=~s/"/&quot;/g;$v}
sub book {
 my $fh=shift;my $cd='';my $pos=0;my $num=0;
 my $put=sub {my $v=shift;print $fh $v or die "写入失败\n";$pos+=length($v)};
 my $part=sub {my($path,$content)=@_;my $b=bytes($content);my $check=0xffffffff;
 for(my $o=0;$o<length($b);$o+=16384){for(unpack 'C*',substr($b,$o,16384)){$check=($check>>8)^$crc[($check^$_)&255]}}
 my $method=0; my $payload=$b;
 if($has_deflate && length($b)>64){
  my $comp='';
  if(IO::Compress::RawDeflate::rawdeflate(\$b=>\$comp) && length($comp)<length($b)){
   $method=8; $payload=$comp;
  }
 }
 my $head=pack('v5V3v2',20,0,$method,0,33,$check^0xffffffff,length($payload),length($b),length($path),0);
 $cd.=pack('Vv',0x02014b50,20).$head.pack('v3V2',0,0,0,0,$pos).$path;
 $put->(pack('V',0x04034b50).$head.$path);$put->($payload);$num++};
 my $ns='http://schemas.openxmlformats.org';my $rel="$ns/officeDocument/2006/relationships";my $main="$ns/spreadsheetml/2006/main";
 my $rels=qq{<Relationships xmlns="$ns/package/2006/relationships">};
 my $types=qq{<Types xmlns="$ns/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>};
 $part->('_rels/.rels',$rels.qq{<Relationship Id="rId1" Type="$rel/officeDocument" Target="xl/workbook.xml"/></Relationships>});
 my $wb=qq{<workbook xmlns="$main" xmlns:r="$rel"><sheets>};my $i=0;
 for my $sh(@s){++$i;my ($name,$data)=@$sh;
 $wb.=qq{<sheet name="$name" sheetId="$i" r:id="rId$i"/>};
 $rels.=qq{<Relationship Id="rId$i" Type="$rel/worksheet" Target="worksheets/sheet$i.xml"/>};
 $types.=qq{<Override PartName="/xl/worksheets/sheet$i.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>};
 my $z=qq{<worksheet xmlns="$main"><sheetViews><sheetView workbookViewId="0"><pane ySplit="1" topLeftCell="A2" activePane="bottomLeft" state="frozen"/></sheetView></sheetViews><cols>};
 for my $j(1..@{$data->[0]}){my $w=($data->[0][$j-1]=~/路径|记录|配置|采集值|说明|条件|限制|程序/)?68:26;$z.=qq{<col min="$j" max="$j" width="$w" customWidth="1"/>}}
 $z.='</cols><sheetData>';my $n=0;
 for my $line(@$data){++$n;$z.=qq{<row r="$n">};my $col=65;for my $val(@$line){my $ref=chr($col++).$n;$z.=qq{<c r="$ref" t="inlineStr"><is><t xml:space="preserve">}.xml($val).'</t></is></c>'}$z.='</row>'}
 my $end=chr(65+$#{$data->[0]}).$n;$part->("xl/worksheets/sheet$i.xml",$z.qq{</sheetData><autoFilter ref="A1:$end"/><pageSetup orientation="landscape" fitToWidth="1" fitToHeight="0"/><headerFooter><oddFooter>&amp;L电脑基础信息核查软件&amp;C第 &amp;P 页 / 共 &amp;N 页&amp;R版权所有 © 胡明尧</oddFooter></headerFooter></worksheet>})}
 $part->('xl/workbook.xml',$wb.'</sheets></workbook>');$part->('xl/_rels/workbook.xml.rels',$rels.'</Relationships>');$part->('[Content_Types].xml',$types.'</Types>');
 my $offset=$pos;$put->($cd);$put->(pack('Vv4V2v',0x06054b50,0,0,$num,$num,length($cd),$offset,0))
}
sub save {
 my $d=outdir() or die "目录不可用，请从菜单 5 选择可写本地目录。\n";
 my $status=$cancel?'已取消，数据不完整':keys(%warn)?'部分完成':'完成';
 my @others=@s;@s=();$total=0;my $r=sheet('报告概览',qw(项目 说明));
 row($r,'计算机名称',$id);row($r,'真实主机名',$host);row($r,'任务',$kind);row($r,'采集开始',stamp($when));row($r,'采集结束',stamp());row($r,'状态',$status);row($r,'执行 UID',$>);row($r,'版本','Linux 2.5.2 · 胡明尧');
 row($r,'说明','仅供授权核查，未加密。依据当前可读取信息生成，请人工复核。');
 for(sort keys %warn){row($r,'提示',$_);sayx("提示  $_")}
 for(@others){row($r,$_->[0],scalar(@{$_->[1]})-1)}row($r,'采集耗时（秒）',time-$when);
 push @s,@others;
 my $q=sheet('采集完整性',qw(分组 状态 记录数 说明));
 for my $g(@others){my $n=@{$g->[1]}-1;row($q,$g->[0],$cancel?'取消':!$n?'无记录，待核实':keys(%warn)?'见概览':'已读取',$n,'数量仅计已记录明细')}
 for(sort keys %warn){row($q,'来源提示','需复核','',$_)}
 
 my $leaf=substr(clean($id),0,48);$leaf=~s{[\\/:*?"<>|]}{_}g;
 $leaf.='_'.strftime('%Y%m%d_%H%M%S',localtime($when))."_$kind";
 my $tmp=$d.'/.pc-'.int(time).'-'.$$.'-'.int(rand(1e9)).'.tmp';
 sysopen(my $fh,$tmp,O_WRONLY|O_CREAT|O_EXCL,0600) or die "不能创建临时报告\n";
 binmode $fh;my @orig=stat($fh);
 my $ours=sub{my @now=lstat($tmp);@now && @orig && $now[0]==$orig[0] && $now[1]==$orig[1]};
 my $final;
 eval{
   book($fh);close($fh) or die "写入失败\n";
   for my $i(1..100){
     my $p=$d.'/'.bytes($leaf.($i==1?'':"_$i").'.xlsx');
     die "目录发生变化\n" unless (outdir()//'') eq $d && $ours->();
     my $nr=({x86_64=>316,aarch64=>276,loongarch64=>276,i686=>353})->{$arch};
     if($nr && syscall($nr,-100,$tmp,-100,$p,1)==0){$final=$p;last}
     next if $nr && $!{EEXIST};
     if(link($tmp,$p)){$final=$p;sayx("临时报告清理失败，请检查保存目录") unless $ours->() && unlink $tmp;last}
     next if $!{EEXIST};die "无法安全提交，请更换本地保存位置\n";
   }
   die "同名文件过多\n" unless $final;1
 } or do{my $err=$@;sayx("临时报告清理失败，请检查保存目录") unless $ours->() && unlink $tmp;die $err};
 sayx("$status  ",dec($final));
}
sub standardize {
 my %old=map {$_->[0]=>$_->[1]} @s; @s=();$total=0;
 my %direct=qw(已安装软件 已安装软件 设备驱动 内核模块 网络配置 网络配置 端口状态 端口状态 运行进程 运行进程 系统服务 服务与定时器 环境变量 运行环境);
 my %t;
 for(qw(硬件信息 操作系统 系统补丁 已安装软件 设备驱动 网络配置 路由配置 端口状态 运行进程 系统服务 系统组件 环境变量 启动项目 计划任务 用户权限 安全配置 共享配置 服务器及容器)){
  if($direct{$_} && $old{$direct{$_}}){my $a=$old{$direct{$_}};push @s,[$_,$a];$total+=@$a-1}
  else{$t{$_}=sheet($_,qw(类别 项目 采集值或说明))}
 }
 for my $key(sort keys %old){
  my ($head,@data)=@{$old{$key}};
  for my $v(@data){
   my ($a,@other)=@$v;my $b=join(' | ',map {($head->[$_+1]//'字段').'='.($other[$_]//'')} 0..$#other);
   my $g=({'磁盘分区'=>'硬件信息','本地账号'=>'用户权限','管理组登记'=>'用户权限','路由与DNS'=>'路由配置','Hosts配置'=>'路由配置','安全配置'=>'安全配置'})->{$key};
   $g=$a=~/^(计算机名|系统|架构|内核|运行秒数)$/?'操作系统':'硬件信息' if $key eq '系统硬件';
   $g='系统补丁' if $key eq '已安装软件' && $a=~/^(linux-image|kernel)(-|$)/;
   if($key eq '服务与定时器'){
    $g=$a=~/\.timer$/?'计划任务':'系统组件';
    row($t{'服务器及容器'},$key,$a,$b) if $a=~/^(docker|containerd|podman|kubelet|nginx|apache2|httpd|sshd?)\./;
    row($t{'启动项目'},$key,$a,$b) if ($other[1]//'') eq 'enabled'
   }
   row($t{$g},$key,$a,$b) if $g
  }
 }
 return if $cancel;
 for my $p(qw(/etc/cron.d /etc/xdg/autostart)){
  if(!-r $p||!-x $p){issue("$p 不可读或不存在");next}
  for(sort entries($p)){row($t{$p=~/cron/?'计划任务':'启动项目'},'文件登记',$_,$p)}
 }
 for(qw(/etc/exports /etc/samba/smb.conf)){row($t{'共享配置'},'配置文件',$_,safe($_)&&-f $_?'存在，生效状态待核实':'未确认')}
 row($t{'系统补丁'},'范围','当前内核',$kernel.'，可配置 baseline.txt 进行离线补丁/包基线对照');
 # Offline patch/package baseline comparison if baseline.txt exists (O_NOFOLLOW + 64 KiB cap inside raw())
 my $missing_base=0;
 my $base_txt=raw('baseline.txt');
 if(length $base_txt){
  my %installed=map { lc($_->[0]) => ($_->[1]//'') } @{$old{'已安装软件'}||[]}[1..$#{$old{'已安装软件'}||[]}];
  for my $line(split /\n/,$base_txt){
   $line=~s/^\x{feff}//;$line=~s/^\s+|\s+$//g;next if !$line||$line=~/^#/;
   my $ok=(index(lc($kernel),lc($line))>=0 || exists $installed{lc($line)})?1:0;
   $missing_base++ unless $ok;
   row($t{'安全配置'},'离线补丁基线',$line,$ok?'已满足':'缺失（高风险待核查）');
  }
 }
 # Security posture comprehensive assessment
 my @risks;
 for my $sr(@{$t{'安全配置'}}[1..$#{$t{'安全配置'}}]){
  push @risks,'PermitRootLogin=yes' if ($sr->[1]//'') eq 'PermitRootLogin' && ($sr->[2]//'')=~/yes/i;
  push @risks,'PermitEmptyPasswords=yes' if ($sr->[1]//'') eq 'PermitEmptyPasswords' && ($sr->[2]//'')=~/yes/i;
 }
 push @risks,"离线基线缺失 $missing_base 项" if $missing_base;
 my $lvl=@risks>=2?'高风险待核查':@risks==1?'需关注':'基础配置正常（仅供参考）';
 row($t{'安全配置'},'安全状态综合评估','综合评级',$lvl);
 row($t{'安全配置'},'安全状态综合评估','关注项摘要',@risks?join('；',@risks):'未发现明显基础配置异常，请结合终端策略人工复核');
}
sub digest {
 require Digest::SHA;
 my $p=safe(ask('本地普通文件绝对路径 > '));die "无效路径或文件类型\n" unless $p && -f $p;
 my $f=open_ro($p,O_RDONLY|O_NOFOLLOW|O_NONBLOCK) or die "打开失败\n";
 my @a=stat $f;die "非普通文件\n" unless @a && S_ISREG($a[2]);
 my $h=Digest::SHA->new(256);my $n=0;
 while(!$cancel){my $l=sysread($f,my $buf,262144);die "读取失败\n" unless defined $l;last unless $l;$h->add($buf);$n+=$l}
 return if $cancel;
 my @b=lstat $p;die "文件发生变化\n" unless @b && $n==$a[7] && join(',',@a[0,1,7,9,10]) eq join(',',@b[0,1,7,9,10]);
 my $hex=$h->hexdigest;sayx($hex);row(sheet('文件校验',qw(路径 字节 SHA256)),dec($p),$n,$hex)
}
sub task {
 my $action=shift;@s=();%warn=();$cancel=$total=0;$when=time;
 die "保存目录不可用。请用 sh start.sh 的菜单 5 选择本地可写目录。\n" unless outdir();
 local $SIG{INT}=sub{$cancel=1};
 if($action eq 'run'){$kind='基础';inventory();standardize()}
 elsif($action eq 'check'||$action eq 'manual'){$kind='专项';die "清单无效或超过 64 KiB\n" if $action eq 'check' && (-l 'check.txt'||!-f 'check.txt'||-s 'check.txt'>65536);my @k=$action eq 'check'?terms(raw('check.txt')):manual();audit(@k)}
 elsif($action eq 'diag'){$kind='自检';my $r=sheet('环境自检',qw(项目 结果));for my $a(['架构',$arch],['内核',$kernel],['UID',"$>"],['Perl',"$^V"],['保存位置',$dir],['DEFLATE压缩',$has_deflate?'可用':'降级未压缩'],['文件索引复用',$use_file_index?'开启':'关闭'],['低扰动无侵略模式',$low_impact?'开启':'标准'],['O_NOATIME保护',$O_NOATIME?'已启用（自动回退）':'平台未定义'],['SHA256',eval{require Digest::SHA;1}?'可用':'模块缺失']){row($r,@$a);sayx(join(' ',@$a))}}
 elsif($action eq 'hash'){$kind='校验';digest();return if $cancel}
 elsif($action eq 'file'){$kind='文件';search()}
 elsif($action eq 'port'){$kind='端口';my $p=ask('输入本机端口，回车列出全部 > ');die "请输入 1 至 65535\n" if length($p)&&($p!~/^[0-9]{1,5}$/||!$p||$p>65535);ports($p)}
 else{die "操作无效\n"}
 save()
}
sayx('电脑基础信息核查软件  Linux 2.5.2    © 胡明尧');
sayx("主机 $host   $arch   UID $>   默认保存到工具包根目录的 Reports");
sayx('报告未加密，仅供授权核查，请人工复核。');
if($mode ne 'start'){eval {task($mode)};if($@){sayx($@);exit 2}exit($cancel?130:0)}
while(1){
 sayx("计算机  $id    保存  $dir    搜索目标:$search_target    索引复用:".($use_file_index?'开':'关')."    低扰动:".($low_impact?'开':'关'));
 print "\n1  一键采集并保存 Excel\n2  专项排查\n3  文件搜索\n4  本机端口查询\n5  修改报告名称及目录\n6  环境自检\n7  文件 SHA-256\n8  文件搜索与低扰动选项（索引复用/文件夹/排除/刷新/低扰动）\n0  退出\n";
 my $op=ask('请选择 > ');last if $op eq '0';
 if($op eq '5'){my $v=ask('报告识别名称（回车保留） > ');$id=$v if length $v;
 my $path=ask('已有目录绝对路径（回车恢复工具包根目录 Reports） > ');my $old=$dir;$dir=length($path)?bytes($path):'Reports';if(!outdir()){$dir=$old;sayx('目录无效，保留原目录')}next}
 if($op eq '8'){
  my $sub=ask('1 切换索引复用  2 目标模式(files/dirs/all)  3 添加排除目录  4 清空排除  5 清空索引  6 增量刷新目录  7 切换低扰动无侵略模式 > ');
  if($sub eq '1'){$use_file_index=!$use_file_index; %file_index=() unless $use_file_index; sayx('文件索引复用: '.($use_file_index?'已开启':'已关闭并清空'))}
  elsif($sub eq '2'){my $t=ask('输入 files / dirs / all > ');$search_target=$t if $t=~/^(?:files|dirs|all)$/}
  elsif($sub eq '3'){my $e=ask('输入排除目录绝对路径 > ');my $se=safe($e);if($se){push @search_excludes,$se;sayx("已添加排除: $se")}else{sayx('路径无效')}}
  elsif($sub eq '4'){@search_excludes=();sayx('已清空排除目录')}
  elsif($sub eq '5'){%file_index=();sayx('已清空文件内存索引')}
  elsif($sub eq '6'){my $rd=ask('输入需增量刷新的目录绝对路径 > ');sayx(refresh_index_dir($rd)?'目录索引已增量刷新':'目录不在已缓存索引范围内')}
  elsif($sub eq '7'){$low_impact=!$low_impact; sayx('低扰动无侵略模式: '.($low_impact?'已开启（更低扫描速率与内存上限）':'已关闭'))}
  next;
 }
 my $act=({1=>'run',2=>'manual',3=>'file',4=>'port',6=>'diag',7=>'hash'})->{$op};next unless $act;
 $act='check' if $op eq '2' && ask('1 手动输入（默认）  2 使用 check.txt > ') eq '2';
 eval{task($act)};sayx($@) if $@
}
