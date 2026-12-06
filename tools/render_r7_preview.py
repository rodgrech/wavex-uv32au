"""Static layout preview using the firmware's actual bitmap fonts and palette."""
from pathlib import Path
import re,struct,zlib
root=Path(__file__).resolve().parents[1]
source=(root/'src/main.c').read_text(encoding='utf-8');fonts=(root/'src/fonts.h').read_text()
colors={n:int(v,16) for n,v in re.findall(r'^#define (C_\w+)\s+0x([0-9A-Fa-f]+)u',source,re.M)}
def rgb(c):return ((c>>11&31)*255//31,(c>>5&63)*255//63,(c&31)*255//31)
font={}
for kind in ['MED','SML']:
 bits=bytes(map(int,re.search(r'F0_'+kind+r'_bits\[\] = \{([^}]+)',fonts).group(1).split(',')))
 meta=list(map(int,re.search(r'Font F0_'+kind+r' = \{ F0_'+kind+r'_bits, ([^}]+)',fonts).group(1).split(',')))
 font[kind]=(bits,*meta)
class Screen:
 def __init__(self):self.p=[rgb(colors['C_BG'])]*(240*320);self.rect(0,0,240,22,'C_BAR')
 def rect(self,x,y,w,h,c):
  col=rgb(colors[c])
  for yy in range(max(y,0),min(y+h,320)):
   for xx in range(max(x,0),min(x+w,240)):self.p[yy*240+xx]=col
 def text(self,x,y,s,kind='SML',fg='C_TEXT',bg='C_BG',scale=1):
  bits,w,h,first,count,stride=font[kind];a=rgb(colors[fg]);b=rgb(colors[bg])
  for c in s:
   if x+w*scale>240:break
   index=ord(c)-first
   if not 0<=index<count:index=0
   data=bits[index*stride:(index+1)*stride]
   for yy in range(h):
    for xx in range(w):
     n=yy*w+xx;v=(data[n>>2]>>(6-((n&3)<<1)))&3
     col=tuple((a[k]*v+b[k]*(3-v))//3 for k in range(3))
     for sy in range(scale):
      for sx in range(scale):
       dx=x+xx*scale+sx;dy=y+yy*scale+sy
       if 0<=dx<240 and 0<=dy<320:self.p[dy*240+dx]=col
   x+=w*scale
 def status(self,title=None):
  self.text(10,2,title or '08:30 AM','SML','C_ONBAR','C_BAR')
  for i in range(4):self.rect(180+i*5,13-i*2,3,4+i*2,'C_ONBAR')
  self.rect(204,5,23,12,'C_ONBAR');self.rect(205,6,21,10,'C_BAR');self.rect(206,7,17,8,'C_ONBAR')
def card(s,x,y,w,h):s.rect(x,y,w,h,'C_TILE');s.rect(x,y,4,h,'C_BLUE')
screens=[]
s=Screen();s.status();s.rect(0,22,240,118,'C_WALL');s.rect(6,30,228,166,'C_TILE')
s.text(18,38,'RFS','MED','C_DIM','C_TILE');s.text(18,62,'RFS FG05','SML','C_TEXT','C_TILE',2)
x=18
for text,col in [('CH 005','C_BLUE'),('SQ 6','C_ORNG'),('RFS','C_GROUP')]:
 w=len(text)*11+14;s.rect(x,112,w,28,col);s.text(x+7,115,text,'MED','C_TEXT' if col=='C_GROUP' else 'C_ONBAR',col);x+=w+6
for i in range(12):s.rect(18+i*17,150,14,14,'C_GREEN' if i<8 else 'C_ORNG' if i<9 else 'C_SEG')
s.text(18,173,'S9  NFM','SML','C_DIM','C_TILE');s.rect(6,204,228,72,'C_TILE');s.text(18,209,'SIDE B','SML','C_DIM','C_TILE');s.text(18,227,'146.520 VFO','MED','C_TEXT','C_TILE');s.text(18,252,'FM','SML','C_DIM','C_TILE');screens.append(('Home',s))
s=Screen();s.status('ZONES');names=['All channels','UHF CB','RFS','Marine','Amateur','Aviation'];counts=[175,93,20,49,10,3]
for i,(name,n) in enumerate(zip(names,counts)):
 y=52+i*32;bg='C_SELR' if i==2 else 'C_TILE';s.rect(12,y-3,216,29,bg);s.text(18,y,str(i+1)+('*' if i==2 else ' ')+' '+name,'MED','C_TEXT',bg);s.text(194,y+3,str(n).rjust(3),'SML','C_DIM',bg)
s.text(24,266,'UP/DOWN: pick OK: use');s.text(24,286,'1-6: select zone');s.text(56,306,'BACK: cancel');screens.append(('Zones',s))
s=Screen();s.status();s.text(76,26,'Settings','MED');s.rect(16,56,208,240,'C_TILE')
for i,(name,val) in enumerate([('Bluetooth','On'),('Mode','CH'),('Offset','0'),('Squelch','6'),('Step','12.5')]):
 y=56+i*48;bg='C_SELR' if i==0 else 'C_TILE';s.rect(20,y+3,200,42,bg);s.rect(28,y+11,26,26,'C_BLUE');s.text(62,y+13,name,'MED','C_TEXT',bg);s.text(178,y+16,val,'SML','C_DIM',bg)
s.text(30,300,'UV-32 AU 6.9 R7 STYLE');screens.append(('Settings',s))
s=Screen();s.status();card(s,8,30,224,64);s.text(18,36,'POCSAG - RX LIVE','SML','C_DIM','C_TILE');s.text(18,58,'148.5875 MHz','MED','C_TEXT','C_TILE');card(s,8,102,224,176)
s.text(18,108,'Example Pager','MED','C_TEXT','C_TILE');s.text(18,134,'RIC 1000001','SML','C_DIM','C_TILE')
message='04 December 2026 19:08:11 TURON CFR DAILY TEST 19:07'
for i in range(5):s.text(18,158+i*23,message[i*18:(i+1)*18],'MED','C_TEXT','C_TILE')
s.text(30,280,'BACK exit 1/3 RX live');s.rect(0,298,240,22,'C_BLUE')
for x,t in [(5,'P1 Older'),(87,'P2 Newer'),(170,'OK Setup')]:s.text(x,300,t,'SML','C_ONBAR','C_BLUE')
screens.append(('Pager history',s))
width=4*260;height=360;pixels=bytearray([230,235,241])*(width*height)
for i,(name,s) in enumerate(screens):
 for y in range(320):
  for x in range(240):
   at=((y+20)*width+i*260+x+10)*3;pixels[at:at+3]=bytes(s.p[y*240+x])
# Nearest-neighbour 2x preserves the bitmap font preview.
rows=[]
for y in range(height):
 row=b''.join(bytes(pixels[(y*width+x)*3:(y*width+x+1)*3])*2 for x in range(width))
 rows.extend([b'\0'+row,b'\0'+row])
def chunk(t,d):return struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d)&0xffffffff)
output=root/'dist/r7-style-preview.png';output.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',width*2,height*2,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(b''.join(rows),9))+chunk(b'IEND',b''))
print(output)
