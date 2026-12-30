#!/bin/sh
set -eu
PCCHECK_SAVED_PATH=${PATH-}; export PCCHECK_SAVED_PATH
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
unset CDPATH ENV BASH_ENV PERL5OPT PERL5LIB PERLLIB PERLIO PERL_UNICODE
umask 077
cd -P -- "$(dirname -- "$0")"
if [ -L bin ] || [ -L bin/pc.pl ] || [ -L native.sh ];then echo "不支持链接的程序路径" >&2; exit 2;fi
LOW_IO=""
if command -v ionice >/dev/null 2>&1;then
 if ionice -c 3 true 2>/dev/null;then LOW_IO="ionice -c 3"
 elif ionice -c 2 -n 7 true 2>/dev/null;then LOW_IO="ionice -c 2 -n 7";fi
fi
LOW_CPU=""
if command -v nice >/dev/null 2>&1 && nice -n 19 true 2>/dev/null;then LOW_CPU="nice -n 19";fi
if ! /usr/bin/perl -f -MFcntl -MPOSIX -MCwd -e 'require 5.016' 2>/dev/null;then
 exec $LOW_IO $LOW_CPU /bin/sh ./native.sh start
fi
exec $LOW_IO $LOW_CPU /usr/bin/perl -f ./bin/pc.pl start
