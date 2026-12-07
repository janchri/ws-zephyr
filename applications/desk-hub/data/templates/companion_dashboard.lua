-- Name: Living Home
local M,H_=math,hub
local sin,abs,pi,fl,mx,mn,fmt,rep,tn,ip,clk,C,D,H=M.sin,M.abs,M.pi,M.floor,M.max,M.min,string.format,string.rep,tonumber,ipairs,H_.clock,H_.config and H_.config()or{},H_.device and H_.device()or{wifi_enabled=true},H_.height
local CY,SN,TI,TZ,FS,BS,HS,PM,ON,HT=(C.city or"Munich"):upper(),C.stop_name or"STOP",C.team_id or 87,C.tz or"CET",(C.focus_min or 25)*60,(C.break_min or 5)*60,(C.hydrate_min or 45)*60,(C.auto_rotate or 20)*10,D.wifi_enabled~=false and not D.ap_mode,D.setup_hint or"Settings -> Wi-Fi"
local WU,MU,BU,ISO="https://api.open-meteo.com/v1/forecast?latitude="..(C.lat or"48.137").."&longitude="..(C.lon or"11.575").."&current=temperature_2m,weather_code,is_day&hourly=temperature_2m,weather_code&forecast_days=1&timezone=auto","https://www.mvg.de/api/bgw-pt/v3/departures?globalId="..(C.stop_id or"de:09162:8").."&limit=10&transportTypes=","https://api.openligadb.de/getmatchdata/bl1","^(%d%d%d%d)%-(%d%d)%-(%d%d)T(%d%d):(%d%d)"
local FL,AL,PL,bU,Z={{"BUS,SBAHN","ALL"},{"BUS","BUS"},{"SBAHN","S-BAHN"}},{c="center",r="right"},{c="CLOCK",w="WX",m="BL1",p="FOCUS",h="SIP"},BU,rep("0",100)
local U,WL,WK,EM,rw={["ä"]="ae",["ö"]="oe",["ü"]="ue",["Ä"]="Ae",["Ö"]="Oe",["Ü"]="Ue",["ß"]="ss"},{SN="SNOW",RN="RAIN",STM="STORM",SUN="SUNNY",CLD="CLOUDY"},{SN="snow",RN="rain",STM="rain",SUN="sun"},{he=0xAFFDC4},mn(52,(H-114)//4)
local G,g,W,PG,AI,DW,RG,rd,mm,as,tb,now,dy,um,lc,nt,S,R,O,OR,SM,T,B,F,LD,off,ax,ms,ur,ev,dm,vx,mp,m_,md,wt,pw,mv,pb,ac,pu,go=rw-2,{},{},{},H_.ai,H_.draw,H_.rig
function rd(n)return fl(n+.5)end;function mm(a,b)return fmt("%02d:%02d",a,b)end;function as(s)return(tostring(s or""):gsub("\195.",U))end;function tb(v)return type(v)=="table"end;function nt(h)return h>=22 or h<6 end
function now()local c=clk();return c.year,c.month,c.day,c.hour,c.minute end
function dy(y,m,d)if m<=2 then y,m=y-1,m+12 end return 365*y+y//4-y//100+y//400+(153*m-457)//5+d-719469 end
function um(y,m,d,h,i)if not y then y,m,d,h,i=now()end return dy(y,m,d)*1440+h*60+i end
function lc(y,m,d,h,i)
if not y then y,m,d,h,i=now()end
local o,l=0,"UTC"
if TZ=="CET"then local s=m>3 and m<10;if m==3 or m==10 then local k=31-(dy(y,m,31)+4)%7;s=m==3 and(d>k or d==k and h>=1)or d<k or d==k and h<1 end;o,l=s and 2 or 1,s and"CEST"or"CET"
elseif TZ~="UTC"then o=tn(TZ)or 0;l=o==0 and"UTC"or(o>0 and"UTC+"..o or"UTC"..o)end
h=h+o;local D_={31,y%4==0 and 29 or 28,31,30,31,30,31,31,30,31,30,31}
if h>=24 then h,d=h-24,d+1;if d>D_[m]then d,m=1,m+1;if m>12 then m,y=1,y+1 end end
elseif h<0 then h,d=h+24,d-1;if d<1 then m=m-1;if m<1 then m,y=12,y-1 end;d=D_[m]end end
return y,m,d,h,i,l end
for k in(C.cards or""):gmatch("[^,%s]+")do local c=k:sub(1,1);if("cwtmph"):find(c,1,1)then PG[#PG+1]=c end end
if #PG==0 then PG={"c","w","t","m","p","h"}end
local P_,P,tk,pm,hm,pt,st,ft,aiA,AB,ao,pax,wa,ma,ba,ds,di,fi,mt,gt,gf,sx,pr,fp,pe,hr,hc,rq,rk,wx,mc,ps1,ps2,gd=H_.avatar.load(),1,0,0,0,0,0,0,850,{t=0},nil,50,3000,450,600,{},1,1,nil,0,0,50,nil,1,FS,HS,0
local sm,nc,A=P_ and P_.set_mood,P_ and P_.nocturnal,{interval=100}
if DW then
S,R,O=DW.span,DW.rect,DW.oval
else
function S(y,a,b,k)y,a,b=rd(y),mx(1,rd(a)),mn(100,rd(b or a));if g[y]and a<=b then g[y]=g[y]:sub(1,a-1)..rep(k or"1",b-a+1)..g[y]:sub(b+1)end end
function R(a,b,c,d,k)for y=rd(b),rd(d)do S(y,a,c,k)end end
function O(a,b,c,d,k)for y=M.ceil(b-d),fl(b+d)do local e=c*M.sqrt(mx(0,1-((y-b)/d)^2));S(y,a-e,a+e,k)end end
end
function OR(x,y,a,b,c,d)O(x,y,a,b);O(x,y,c,d,"0")end
function SM(n)if n then OR(91,6,5,5,3.8,3.8);local p=((um()-15786374)/42524.05)%1;local c=M.cos(p*2*pi);for y=2,10 do local w=M.sqrt(mx(0,25-(y-6)^2));if p<.5 then S(y,91-w,91+c*w)else S(y,91-c*w,91+w)end end else O(91,6,3.8,3.8);for i=0,7 do local a=i*pi/4+tk*.04;S(6+sin(a)*5.6,91+M.cos(a)*5.6)end end end
function T(s,x,y,z,w,a)W[#W+1]={text=s,x=x,y=y,scale=z,width=w,align=AL[a]}end
function B(x,y,w,h,v)W[#W+1]={type="rect",x=x,y=y,width=w,height=h,inverse=v}end
function F(x,y,w,h,b)B(x,y,w,h);B(x+b,y+b,w-b*2,h-b*2,1)end
function LD(s)T(s,10,12,3);T("Loading",10,50,2)end;function off(p)return not ON and("wtm"):find(p,1,1)end;function ax()return P_ and P_.anchor().x or 50 end;function ms()return mc and mc[3].." "..(mc[5]or"-")..":"..(mc[6]or"-").." "..mc[4]end
function ur()local p,d=PG[P],ds[di];return pt+st+ft+gt>0 or p=="t"and d and dm(d)<=5 or p=="p"and not fp or p=="h"and hr<=0 end
function ev(k)if AI and AI.event then AI.event(k)end end
function dm(d)return mx(0,fl(((d[4]and d[7]or d[6]or 0)//1000-um()*60-(clk().second or 0)+30)/60))end
function vx(m)return m==0 and 72+tk*2%28 or m<=2 and 72+tk%2 or m<=5 and 14+(5-m)*10+tk%6 or 4+tk//3%14 end
function mp(m)
if not m then return ON and"Loading"or"Offline","next"end
if m[7]then return"FINAL","finished"end
local d=m[9]and um()-m[9];if not d then return"SCHED","next"end
if d<0 then local y,o,k,h,i=m[8]:match(ISO);if y then local _,a,b,c,e,z=lc(tn(y),tn(o),tn(k),tn(h),tn(i));return fmt("%02d-%02d %02d:%02d %s",a,b,c,e,z),"next"end;return"SOON","next"end
return d<=150 and((d<45 and"~"..d.."'"or d<60 and"~HT"or d<105 and"~"..(d-15).."'"or"~90+'").." LIVE")or"FINAL",d<=150 and"live"or"finished"end
function m_()
local p=PG[P]
if pt>0 then return"cheer","<3 Happy!"elseif st>0 then return"cheer","Hydrated! ("..hc.."c)"elseif ft>0 then return"cheer","Mode: "..FL[fi][2]elseif off(p)then return"idle",HT
elseif p=="c"then local _,_,_,h=lc();return nt(h)and(nc and"chase"or"sleep")or"idle"
elseif p=="w"then local k=wx and wx.k or"cloud";return k=="rain"and"rain"or k=="snow"and"cheer"or k=="night"and(nc and"chase"or"sleep")or"idle"
elseif p=="t"then local d=ds[di];if not d then return"idle","Loading"end;local m,s,l=dm(d),d[2],d[5];return m<=2 and"alert"or m<=5 and"hurry"or l>=5 and"rain"or"idle",m==0 and s.." leaving!!"or m<=2 and"RUN! "..s.." "..m.."m!"or m<=5 and"Keys! "..s.." "..m.."m"or l>=5 and"MVG +"..l.."m!"or"Wait "..s
elseif p=="m"then local _,h=mp(mc);if gt>0 then return"cheer",mc and mc[10]and"GOAL! "..mc[10]or"GOOOAL!!"elseif h=="live"then return"hurry"elseif h=="finished"and mc then if mc[1]==TI or mc[2]==TI then local f,o=mc[1]==TI and mc[5]or mc[6],mc[1]==TI and mc[6]or mc[5];if f and o and f~=o then return f>o and"cheer"or"rain",f>o and"Victory!!"or"Tough loss"end end;return"sleep","FT!"end
elseif p=="p"then return not fp and"alert"or pr and"calm"or"idle",not fp and"BREAK!!"or pr and"Focus..."or"Select:start"
else return hr<=0 and"alert"or"idle",hr<=0 and"Drink!"or"Hydrated"end return"idle"end
function md()if sm and(AB.t==0 or ur())then sm(m_())end end
function wt(c)c=tn(c)or 0;return c>=95 and"STM"or c>=85 and"SN"or c>=80 and"RN"or c>=71 and"SN"or c>=51 and"RN"or c>=45 and"FOG"or c<=1 and"SUN"or"CLD"end
function pw(d)
local u=d.current;if not tb(u)then return end;local tp,dy=tn(u.temperature_2m),tn(u.is_day);if not tp then return end
local t,fc,h=wt(u.weather_code),{},d.hourly;local k,l,ht=dy==0 and"night"or WK[t]or"cloud",dy==0 and"CLEAR"or WL[t]or t,tb(h)and h.temperature_2m
if tb(ht)then local c=h.weather_code or{};for _,s in ip({{10,"AM"},{13,"NOON"},{18,"PM"}})do local v=tn(ht[s[1]]);if v then fc[#fc+1]={s[2].." "..wt(c[s[1]]),rd(v).."C"}end end end
wx={t=rd(tp),k=k,l=l,fc=fc};if PG[P]=="w"then md()end end
function mv(l)
local o={};for _,i in ip(l)do if not i.cancelled and i.label and i.destination then o[#o+1]={i.transportType=="SBAHN",as(i.label),as(i.destination),i.realtime,tn(i.delayInMinutes)or 0,tn(i.plannedDepartureTime),tn(i.realtimeDepartureTime)};if #o>=6 then break end end end
if #o>0 then ds=o;di=mn(di,#ds)end;if PG[P]=="t"then md()end end
function pb(l)
if #l==0 then return end;local x,nw,pk,a,b,dn,dt,y,o,d,h,i,k,fv,r0,bo,lt,s1,s2=l[1],um()
local function N(t)return as(t.shortName~=""and t.shortName or t.teamName)end
if bU==BU and x.leagueSeason and x.group then bU=BU.."/"..x.leagueSeason.."/"..x.group.groupOrderID;ba=600;return end
for _,m in ip(l)do a,b,dn,dt=m.team1,m.team2,m.matchIsFinished,m.matchDateTimeUTC
if a and b then y,o,d,h,i=(dt or""):match(ISO);k,fv=y and um(tn(y),tn(o),tn(d),tn(h),tn(i)),a.teamId==TI or b.teamId==TI
if fv or not dn and k and nw>=k and nw-k<=150 and not pk or not pk then
r0,bo,lt=nil,-1,m.goals and m.goals[#m.goals];for _,r in ip(m.matchResults or{})do o=r.resultOrderID or 0;if o>bo then r0,bo=r,o end end
s1,s2=r0 and r0.pointsTeam1,r0 and r0.pointsTeam2;if not dn and lt and lt.scoreTeam1 then s1,s2=lt.scoreTeam1,lt.scoreTeam2 end
pk={a.teamId,b.teamId,N(a),N(b),s1,s2,dn,dt,k,lt and lt.goalGetterName and as(lt.goalGetterName)};if fv then break end end end end
s1,s2=pk and pk[5],pk and pk[6];if s1 and s2 then if ps1 and(s1>ps1 or s2>ps2)then gd,gt,gf,sx=s1>ps1 and 1 or 0,126,0,mx(32,mn(68,ax()));ev("goal")end;ps1,ps2=s1,s2 end
mc=pk;mt=pk and pk[9]and abs(nw-pk[9])<=720;if PG[P]=="m"then md()end end
function ac()
local p,d=PG[P],ds[di]
if p=="c"then local _,_,_,h,m=lc();return fmt("clock %02d:%02d n=%d lamp=92",h,m,nt(h)and 1 or 0)
elseif p=="w"then return"wx "..CY..(wx and" "..wx.t.."C "..wx.l or"").." prop=91"
elseif p=="t"then return"transit "..SN..(d and" "..d[2].." "..dm(d).."m +"..d[5]or"").." sign=92"
elseif p=="m"then local _,h=mp(mc);return"match "..h..(ms()and" "..ms()or"")
elseif p=="p"then return"pomo "..(fp and"focus"or"break")..(pr and" on "or" off ")..(pe//60).."m glass=92"
else return"water cups="..hc..(hr<=0 and" DUE"or"").." cup=92"end end
function pu()
if AI and AI.enabled()and tk>=30 then local b=AI.poll();if tb(b)and b.caption then if sm then sm(b.act or b.mood,b.caption)end;if b.kf and RG then RG.play_clip(b)end;b.t=80;AB=b elseif aiA>=900 and AI.request(ac())then aiA=0 end end
local h=H_.http;if not ON or tk<8 or not(h and h.get)then return end
if rq then local r=h.poll(rq);if r then local k=rk;rq,rk=nil,nil;if r.status==200 and r.body then local d=h.json_decode(r.body,true);if tb(d)then(k=="w"and pw or k=="m"and mv or pb)(d)end end end;return end
local u,k;if ma>=450 then u,k=MU..FL[fi][1],"m"elseif wa>=3000 then u,k=WU,"w"elseif ba>=600 then u,k=bU,"b"end
if u then local id=h.get(u);if id then rq,rk=id,k;if k=="m"then ma=0 elseif k=="w"then wa=0 else ba=0 end end end end
function go(dl,m)
for _=1,#PG do P=(P-1+dl)%#PG+1;local p=PG[P];if m or(p~="m"or mt)and(p~="p"or pr)then break end end
pm=0;if m or ur()then AB.t,ao=0,false end;if m then hm=300 end;md()end
md()
A.render=function(e)
local p,a,b,d,f,h,i,k,l,m,n,o,q,r,s,t,u,v,w,x,y,z=PG[P]
if e=="left"or e=="right"then go(e=="left"and -1 or 1,1)
elseif e=="select"then
if p=="p"then pr=not pr;hm=pr and 600 or 0 elseif p=="h"then hc,hr,st=hc+1,HS,22;ev("sip")elseif p=="t"then fi,ma,rq,hm,ft=fi%#FL+1,450,nil,200,14 elseif p=="m"then ba=600 else pt,aiA=18,900;ev("pet");if p=="w"then wa=3000 end end;md()
elseif e=="tick"then
tk,pm,wa,ma,ba,aiA,hm=tk+1,pm+1,wa+1,ma+1,ba+1,aiA+1,mx(0,hm-1)
b=AB;if b.t>0 then b.t=b.t-1;if b.t==0 then if b.next_caption and sm then sm(b.next_act or b.next_mood or"idle",b.next_caption);AB={t=65,focus_x=b.next_x or b.focus_x,move=b.next_move,emote=b.next_emote}else md()end end end
z=pt+st+ft;pt,st,ft=mx(0,pt-1),mx(0,st-1),mx(0,ft-1);if z>0 and pt+st+ft==0 then md()end
if gt>0 then gt=gt-1;gf=(gf+1)%42 end
if tk%10==0 then if pr then if pe>0 then pe=pe-1 else ev(fp and"focus"or"break");fp=not fp;pe=fp and FS or BS;md()end end;if hr>0 then hr=hr-1;if hr==0 and p=="h"then md()end end end
if p=="t"and #ds>1 and tk%50==0 then di=di%#ds+1;md()end
if PM>0 and hm==0 and not pr and pm>=PM then go(1)end
pu();p=PG[P];_,_,_,h=lc();d,f,q=ds[di];m=d and dm(d)or 9
if p=="c"then f=nt(h)and not nc and 64 or nil;q=92
elseif p=="w"then k=wx and wx.k or"cloud";f=(k=="snow"or k=="night"and not nc)and 64 or nil;q=92
elseif p=="t"then x=vx(m);q=not(d and d[1])and x+8 or nil;f=q and(m<=2 and 48 or 74)or m==0 and mn(68,x-8)or m<=2 and 54 or d and d[5]>=5 and 68 or nil
elseif p=="m"then _,h=mp(mc);f=gt>0 and(gd==1 and 84 or 16)or h=="live"and 50+sin(tk*.07)*24 or 50
elseif p=="p"then f=fp and 64 or nil;q=92
else f=(hr<=0 or st>0)and 66 or 62;q=92 end
b=AB;ao=b.t>0 and not ur();v=ao and b.move or"";s=v=="sneak"or v=="chill"
if ao then x=b.focus_x or f or 50;f=v=="pace"and mx(20,mn(74,x+rd(sin(tk*.24)*16)))or x end
if P_ then o={focus_x=f,avoid_x=q};if not s or tk%2==0 then P_.step("tick",o)end;if v=="dash"and tk%2==1 then P_.step("tick",o)end end end
p=PG[P];l,n=PL[p]or FL[fi][2],p=="m"or p=="t"
if DW then DW.begin(100,rw)else g={};for j=1,rw do g[j]=Z end end;S(G,1,100);W={{type="grid",x=0,y=96,cols=100,rows=rw,scale=4}};B(8,93,384,1)
if p=="c"then
y,o,d,h,i,z=lc();k=nt(h);SM(k);S(G-1,90,96);R(94,G-11,94,G-2);R(88,G-12,92,G-10)
if k then for j=1,8,2 do S(G-10+j+tk%2,89-j)end end;T(mm(h,i),10,8,4);T(fmt("%04d-%02d-%02d %s",y,o,d,z),12,58,2)
elseif p=="w"then
k=wx and wx.k or"cloud"
if k=="rain"then O(24,8,5,2.6);O(32,7,5,3);O(74,8,5,2.8);O(84,8,5,2.8);O(79,6,6,3.4);for j=1,12 do S(12+(tk*2+j*7)%mx(1,G-14),(j*19+tk*2)%92+4)end
elseif k=="snow"then for j=1,14 do S(4+(tk+j*5)%mx(1,G-6),(j*17+rd(sin(tk*.08+j)*4))%92+4)end;OR(91,G-4,4,3.4,2.6,2);OR(91,G-10,2.8,2.4,1.6,1.2);S(G-13,88,94)
elseif k=="sun"or k=="night"then SM(k=="night")
else x=74+sin(tk*.03)*4;O(x-6,9,6,3);O(x+6,9,6,3);O(x,6,7,3.8)end
if ON then if wx then T(wx.t.."C",10,4,4);T(wx.l,122,6,3);T(CY,122,32);B(10,50,380,1);for j,c in ip(wx.fc)do x=10+(j-1)*130;if j>1 then B(x-6,55,1,32)end;T(c[1],x,54);T(c[2],x,70,2)end else LD(CY.." WX")end end
elseif p=="t"then
R(92,G-15,93,G-1);OR(92.5,G-19,4,4,2.6,2.6);R(91,G-21,91,G-17);R(94,G-21,94,G-17);S(G-19,91,94)
d=ds[di];m,s=d and dm(d)or 9,d and d[1];x,y,w=vx(m),s and 5 or G-4,s and 21 or 16
if d and d[5]>=5 then O(86,6,3.5,2.2);O(91,6,3.5,2.2);if tk%4<2 then S(10,88);S(12,91)end end
if s then S(1,1,100);R(x+6,2,x+8,2);R(x,3,x+20,7);for j=2,16,4 do R(x+j,4,x+j+2,5,"0")end
else R(x,G-7,x+15,G-2);for j=2,11,3 do R(x+j,G-6,x+j+1,G-4,"0")end;O(x+3,G-1,1.3,1.3);O(x+12,G-1,1.3,1.3)end
if m<=2 and tk%4<2 then S(y,x+w,x+w+1)elseif m==0 then S(y,x-3,x-2);S(y-1,x-5,x-4)end
if ON then if d then u=d[3];F(10,8,74,34,2);T(d[2],10,13,3,74,"c");T(#u>13 and u:sub(1,12).."."or u,90,14,2,142);k=m==0 or m>99;T(m==0 and"NOW"or m.."m",232,k and 13 or 4,k and 3 or 4,100,"r");T((d[4]and"LIVE"or"SCHED")..(d[5]>0 and" +"..d[5].."m"or""),10,50,2);if #ds>1 then o=ds[di%#ds+1];T("Next: "..o[2].." "..dm(o).."m",172,52,1,220,"r")end;T(SN,10,74)else LD(SN)end end
elseif p=="m"then
for j=2,99,5 do S(G+1,j,j+1)end;q=G-17;R(5,q,12,q+1);R(89,q,96,q+1)
for j=q+1,G-1 do b=mx(1,rd(5-(j-q)/17*4));S(j,b);S(j,11,12);S(j,89,90);S(j,101-b);for c=b+1,10,2 do if(c+j)%3==0 then S(j,c);S(j,101-c)end end end
s,h=mp(mc);x,y=50,G-3.5
if gt>0 then k,o=gd==1 and 89 or 12,gd==1 and 95 or 6;if gf<=14 then u=gf/14;x,y=sx+(k-sx)*u,G-4-sin(u*pi*.85)*14 else u=(gf-14)/28;x,y=o,G-3.5-abs(sin(u*pi*2.5))*(1-u)*8 end
elseif h=="live"then x,y=50+sin(tk*.07)*24,G-3.5-abs(sin(tk*.25))*5 end
OR(x,y,3.2,3.2,2,2);O(x,y,.9,.9);if ON then T(ms()or"BL1",10,10,3,318);T(s,10,50,2)end
elseif p=="p"then
d,b,t=1-pe/(fp and FS or BS),G-1,G-17;S(G+1,1,mx(1,100*d));R(87,t,97,t+1);R(87,b-1,97,b);f,o=rd((1-d)*6),rd(d*6)
for j=1,6 do w,u,v=4-fl(j*.55),t+1+j,b-1-j;S(u,92-w,92+w);S(v,92-w,92+w);if w>1 then if j<=6-f then S(u,93-w,91+w,"0")end;if j>o then S(v,93-w,91+w,"0")end end end
S(b-8,91,93);if pr and pe>0 then S(b-7+tk%5,92)end;T(mm(pe//60,pe%60),10,8,4);T(not fp and"BREAK!"or pr and"FOCUS"or"PAUSED",12,56,3);T("Select: "..(pr and"pause"or"start"),220,62,1,172,"r")
else
v=rd((st>0 and 1-st/22 or hr/HS)*12)
for j=0,15 do y,h=G-16+j,4.6-j*.073;k,r=rd(92-h),rd(92+h);S(y,k,r);if j<14 and 14-j>v then S(y,k+1,r-1,"0")end end
T(hr<=0 and"DRINK!"or mm(hr//60,hr%60),10,8,4);T(hc.." cup"..(hc==1 and""or"s").." | Select to sip",12,58,2)end
if off(p)then T("SETUP WI-FI",10,10,3);T(HT,10,46,2)end
b,x=AB,ax();h=ao and b.move=="hop"and fl(abs(sin(tk*.55))*4)or 0
if h==1 then S(G-1,x-5);S(G-1,x+5)elseif ao and b.move=="dash"and tk%2==0 then d=x>=pax and -1 or 1;S(G-1,x+d*6,x+d*8);S(G-3,x+d*7,x+d*9)end;pax=x
o=pt+st>0 and EM.he or nil
if o then y=mx(2,rd(G-25-h-sin(tk*.35)*2));for j=0,24 do if(o>>(24-j))&1==1 then S(y+j//5,x-2+j%5)end end end
q={cols=100,ground=G-h,no_floor=1,no_sky=1,no_props=n}
if P_ and DW then P_.draw_rig(q);if DW.direct then W[1].draw_buf=1 else W[1].cells=DW.cells()end elseif DW then if DW.direct then W[1].draw_buf=1 else W[1].cells=DW.cells()end else W[1].cells=table.concat(g)end
F(338,6,54,18,1);T(l,338,7,1,54,"c")
if #PG>1 then for j=1,#PG do a=j==P;B(390-(#PG-j)*8,28,a and 6 or 3,a and 4 or 3)end end
T(P_ and P_.caption()or"",8,H-17,1,384,"c");return W end
return A
