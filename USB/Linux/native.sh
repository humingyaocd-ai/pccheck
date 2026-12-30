#!/bin/sh
set -eu
PCCHECK_SAVED_PATH=${PCCHECK_SAVED_PATH-${PATH-}}; export PCCHECK_SAVED_PATH
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
unset CDPATH ENV BASH_ENV
umask 077
cd -P -- "$(dirname -- "$0")"
if [ -L bin ] || [ -L bin/pc-native-x64 ];then echo "不支持链接的程序路径" >&2; exit 2;fi
if [ "$(uname -m)" != x86_64 ] || [ ! -x bin/pc-native-x64 ];then
 echo '精简模式需要 x86_64 和允许执行的本地目录。可将整包复制到获准目录后再运行。' >&2;exit 2
fi
echo 'Linux 精简模式。仅含可读取的本机线索，缺项请人工核实。'
collect(){
 awk -v n="$1" -v key="$2" 'NF {print n "\t" key "\t" $0}' 
}
readlocal(){
 if [ -f "$3" ] && [ -r "$3" ];then collect "$1" "$2" <"$3";fi
}
inventory(){
 uname -srmo | collect 2 系统
 awk '/^(model name|Hardware)/ {print;exit}' /proc/cpuinfo | collect 1 处理器
 awk '/^MemTotal/' /proc/meminfo | collect 1 内存
 readlocal 1 分区 /proc/partitions
 uname -r | collect 3 当前内核
 if [ -r /var/lib/dpkg/status ] && command -v dpkg-query >/dev/null;then
  dpkg-query -W -f='${db:Status-Abbrev} ${Package} ${Version} ${Architecture}\n' | awk '$1=="ii"' | collect 4 dpkg
 elif command -v rpm >/dev/null;then rpm -qa | collect 4 rpm;fi
 readlocal 5 内核模块 /proc/modules
 if command -v ip >/dev/null;then ip -o addr show | collect 6 IP;ip -o link show | collect 6 网卡;ip -o route show | collect 7 路由;else readlocal 6 网卡 /proc/net/dev;readlocal 7 路由 /proc/net/route;fi
 if command -v ss >/dev/null;then ss -H -lntu | collect 8 监听;else
  for p in tcp tcp6 udp udp6;do readlocal 8 "$p 原始十六进制" "/proc/net/$p";done
 fi
 if command -v ps >/dev/null;then ps -eo pid=,uid=,comm= | collect 9 进程;fi
 for p in /etc/systemd/system/* /usr/lib/systemd/system/* /etc/cron.d/* /etc/xdg/autostart/*;do
  [ -e "$p" ] || continue
  case "$p" in
  *.service) printf '10\t服务文件\t%s\n' "$p";;
  *.timer|/etc/cron.d/*) printf '14\t任务登记\t%s\n' "$p";;
  *.desktop) printf '13\t自启文件\t%s\n' "$p";;
  esac
  case "$p" in *docker.service|*containerd.service|*podman.service|*httpd.service|*sshd.service)printf '18\t服务文件\t%s\n' "$p";;esac
 done
 awk '{print $1}' /proc/modules | collect 11 已载入模块
 printf '%s\n' "${PCCHECK_SAVED_PATH-}" | awk '!/@|:\/\//' | collect 12 启动前PATH
 awk -F: '{print $1,$3,$4,$7}' /etc/passwd | collect 15 本地账号
 readlocal 16 SELinux /sys/fs/selinux/enforce
 readlocal 16 AppArmor /sys/module/apparmor/parameters/enabled
 for p in /etc/exports /etc/samba/smb.conf;do if [ -f "$p" ];then printf '17\t配置文件存在\t%s\n' "$p";fi;done
 echo END
}
LOW_IO=""
if command -v ionice >/dev/null 2>&1;then
 if ionice -c 3 true 2>/dev/null;then LOW_IO="ionice -c 3"
 elif ionice -c 2 -n 7 true 2>/dev/null;then LOW_IO="ionice -c 2 -n 7";fi
fi
LOW_CPU=""
if command -v nice >/dev/null 2>&1 && nice -n 19 true 2>/dev/null;then LOW_CPU="nice -n 19";fi
run(){
 $LOW_IO $LOW_CPU sh -c 'exit 0' 2>/dev/null || { LOW_IO=""; LOW_CPU=""; }
 inventory | $LOW_IO $LOW_CPU ./bin/pc-native-x64 "$1" || { echo '未生成报告，请检查本地目录权限、清单及工具。' >&2;return 2; }
}
case "${1-start}" in
 run|check) run "$1";;
 start) while :;do
 echo '1 基础采集   2 按 check.txt 筛选   6 环境自检   0 退出'
 read -r op || break
 case "$op" in 0) break;;1) run run || :;;2) run check || :;;6) uname -sm;for t in awk ip ss ps dpkg-query rpm;do command -v "$t" || echo "未找到 $t";done;;esac
 done;;
 *)exit 2;;
esac
