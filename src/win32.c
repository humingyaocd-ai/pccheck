#include "win.h"

/* GCC emits these routines for 64-bit division in an x86 freestanding build. */
Q __udivmoddi4(Q dividend,Q divisor,Q *rest) {
    Q quotient=0, remaining=0;
    for(U i=64;i>0;i--) {
        Q carry=remaining>>63;
        remaining=(remaining<<1)|((dividend>>(i-1))&1u);
        if(carry || remaining>=divisor) {
            remaining-=divisor;
            quotient|=(Q)1<<(i-1);
        }
    }
    if(rest) *rest=remaining;
    return quotient;
}
Q __udivdi3(Q dividend,Q divisor) { return __udivmoddi4(dividend,divisor,0); }
Q __umoddi3(Q dividend,Q divisor) {
    Q rest;
    __udivmoddi4(dividend,divisor,&rest);
    return rest;
}
int64_t __divdi3(int64_t dividend,int64_t divisor) {
    Q a=(Q)dividend,b=(Q)divisor;
    if(dividend<0) a=0-a;
    if(divisor<0) b=0-b;
    Q quotient=__udivdi3(a,b);
    return (int64_t)((dividend<0)!=(divisor<0) ? 0-quotient : quotient);
}
