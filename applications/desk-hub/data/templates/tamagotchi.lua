-- Name: Pocket Pet
local c,z=100,4
local r=math.min(60,math.floor((hub.height-28)/z))
local f,h,eng=80,80,80
local sel,t,sl=1,0,false
local msg,dl="HELLO!",20
local acts={"FEED","PLAY","SLEEP"}
local n,q,s,a=0,0,{},nil
local id=0
local k,ex=0,0
local fs={
{"BONE APPETIT!",{"b183","b1c7","bfe","bfe","b1c7","b183"}},
{"SPACE CAKE!",{"b10","b38","b7c","b54","bfe","baa","bfe"}},
{"PIZZA PARTY!",{"b1ff","bd6","bfe","b5c","b74","b38","b10"}},
}
local ts={
{"BOING!",{"b7c","bce","b1b3","b17d","b1b3","bce","b7c"}},
{"TO THE MOON!",{"b10","b38","b7c","b6c","b7c","bfe","baa","b28"}},
{"QUACK ATTACK!",{"b38","b68","b3e","bfe","b1fc","bf8","b70"}},
}
local function say(text)
msg,dl=text,t+20
end
local function u(e)
if e=="left" then sel=(sel-2)%3+1
elseif e=="right" then sel=sel%3+1
elseif e=="select" then
if sel==3 then
sl=not sl
say(sl and "GOOD NIGHT!" or "GOOD MORNING!")
elseif s[1] and s[2] then say("BOTH SIDES FULL!")
elseif sel==2 and eng<10 then say("TOO TIRED!")
else
local i=s[1] and 2 or s[2] and 1 or math.random(2)
local it
if sel==1 then n=n%#fs+1; it=fs[n]
else q=q%#ts+1; it=ts[q] end
id=id+1
s[i]={it=it,k=sel,o=id}
if sl then say("Z Z Z...") end
end
end
if e=="tick" then
t=t+1
if not sl and not a and t%240==0 then
k,ex=math.random(3),t+20
say(({"KING FLUFF!","ARRR!","LOOKING COOL!"})[k])
end
if t%40==0 then
f=math.max(0,f-2)
if sl then eng=math.min(100,eng+5)
else eng,h=math.max(0,eng-2),math.max(0,h-2) end
end
if not sl then
if not a then
if s[1] and s[2] then
a=s[1].o<=s[2].o and 1 or 2
else a=s[1] and 1 or s[2] and 2 or nil end
if a then s[a].p=0; say(s[a].it[1]) end
end
if a then
local it=s[a]
it.p=it.p+1
if it.it==ts[3] then msg=it.p%8<4 and "QUACK!" or "QUACK QUACK!" end
if it.p>=16 then
if it.k==1 then f=math.min(100,f+20)
else h,eng=math.min(100,h+20),math.max(0,eng-10) end
s[a],a=nil,nil
say(it.k==1 and "YUMMY!" or "SO FUN!")
end
end
end
end
if t>=dl and not a then
if sl then msg="Z Z Z..."
elseif f<30 then msg="I'M HUNGRY!"
elseif eng<30 then msg="I'M SLEEPY..."
elseif h<30 then msg="LET'S PLAY!"
else msg="HELLO, FRIEND!" end
end
end
local function v()
local ls={}
for y=1,r do ls[y]=string.rep("0",c) end
local function d(x,y,sh,sz)
sz=sz or 1
for i,px in ipairs(sh) do
local w=px:sub(1,1)
if w=="a" or w=="b" or w=="c" then
local bits=w=="a" and 11 or w=="b" and 9 or 21
local n=tonumber(px:sub(2),16); px=""
for j=bits-1,0,-1 do px=px..(n>>j&1) end
if w=="a" then px=px..px:sub(1,10):reverse() end
end
if sz==2 then px=px:gsub(".","%0%0") end
for j=0,sz-1 do
local row=y+(i-1)*sz+j
if row>=1 and row<=r then
ls[row]=ls[row]:sub(1,x-1)..px..ls[row]:sub(x+#px)
end
end
end
end
local bl=sl or t%24==0
local ey=bl and "a0" or "a50"
if a and not bl then
ey=a==1 and "cc030" or "c18060"
end
local mo=(f<30 or h<30 or eng<30) and
"a7" or "c2200"
if a and t%4<2 then mo="c3e00" end
local bo=not sl and t%8<4 and 1 or 0
if a and s[a].it==ts[2] and t%4<2 then bo=2 end
d(30,3-bo,{
"a60","af0","a1ff",
"a3ff","a7ff","a700",
"a70",ey,"a70",
"a700",mo,"a707",
"a380","a1ff","aff",
"ae0","a1e0",
},2)
d(22,39,{string.rep("1",58)})
if t<ex and not sl and not a then
if k==1 then d(45,2,{"10101","11111"},2)
elseif k==2 then d(38,16,{"11111","11111"},2)
else d(37,16,{"1110111","1011101","1110111"},2) end
end
if a and s[a].it==ts[2] then d(46,3,{"01110","10001"},2) end
for i=1,2 do
if s[i] then
local bob=a==i and not sl and t%4//2 or 0
local x=i==1 and 5 or 76
if a==i and s[i].it==ts[1] then x=x+(i==1 and 1 or -1)*(t%8) end
d(x,17+bob,s[i].it[2],2)
end
end
if sl then d(78,5,{"11111","00010","00100","01000","11111"}) end
return {
{type="grid",x=0,y=28,cols=c,rows=r,scale=z,cells=table.concat(ls)},
{text="POCKET PET",x=8,y=4,scale=2},
{text=msg,x=130,y=6,width=265,align="center"},
{text="FOOD "..f.."   FUN "..h.."   ENERGY "..eng,
x=0,y=28+z*42,width=400,align="center"},
{text=(sel==1 and "> " or "  ")..acts[1]..
(sel==2 and "    > " or "      ")..acts[2]..
(sel==3 and "    > " or "      ")..acts[3],
x=0,y=28+z*50,width=400,align="center"},
}
end
return {interval=250,render=function(e) u(e); return v() end}
