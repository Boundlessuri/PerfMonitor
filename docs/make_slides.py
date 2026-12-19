# -*- coding: utf-8 -*-
import os
from PIL import Image, ImageDraw, ImageFont
from pptx import Presentation
from pptx.util import Inches, Pt
from pptx.dml.color import RGBColor

BASE = os.path.dirname(os.path.abspath(__file__))
IMG = os.path.join(BASE, 'images')
OUT = os.path.join(BASE, 'slides')
os.makedirs(OUT, exist_ok=True)

BG=(247,248,250); FG=(23,24,27); MUT=(99,104,114); ACC=(94,106,210); CARD=(255,255,255); BORD=(228,230,235)
def F(sz, bold=False):
    p = 'C:/Windows/Fonts/msyhbd.ttc' if bold else 'C:/Windows/Fonts/msyh.ttc'
    if not os.path.exists(p): p = 'C:/Windows/Fonts/simhei.ttf'
    return ImageFont.truetype(p, sz)

slides = [
  dict(kind='cover', title='PerfMonitor', sub='给 AMD Ryzen 用的 Windows 性能监视器', foot='打开就在记录 · C++ Win32 · 单 exe'),
  dict(title='监控页：打开就在记录', img='01-monitor.png', bullets=['默认 6 张卡：IPC、L3 缺失率、分核心占用、温度、内存带宽、分支预测失误','其余的卡（帧时间、有效频率、功耗、VID）在「选择监控指标」里勾，cards.txt 记住','左下角选卡，右上角 Start 才开始记一份报告']),
  dict(title='处理器页：认架构、认配置', img='02-processor.png', bullets=['CPUID → 架构名：Zen2 (Matisse)，最高加速 4100 MHz（AMD 官网规格）','uProf 配置只列同家族的几份，点一下覆盖自动选择','核心勾选持久化（最多 64 逻辑核）']),
  dict(title='报告：点开任意一份', img='03-reports.png', bullets=['KPI + 3×3 指标卡 + 结论与建议','头部：对比 / 导出 / 删除 / 重播动效 / 已完成','左侧：滚动条、搜索框、收藏星标、全部·收藏 筛选、批量删除']),
  dict(title='指标详情：点一张卡', img='04-metric-detail.png', bullets=['时间序列大图 + 平均值 / P99 / 最大值 / 样本数','鼠标悬停有十字线和读数（含最大点标签）','底部「说明」写清这是什么、怎么看']),
  dict(title='分核占用：每个核心都能看', img='05-report-cores.png', bullets=['总览只显示六核平均；点进去是各核心卡片（均值 / 最忙 / 最闲）','每张卡：平均占用 + 迷你曲线 + 偏忙·均衡·空闲','再点某个核心 → 单核详情（06）']),
  dict(title='单核详情', img='06-core-detail.png', bullets=['大图 + 平均值 / P99 / 最大值 / 样本数','>20 线程时目录自动切 8 列，不再截断']),
  dict(title='温度 / 电压：用户态直读 SMN', bullets=['温度：SMN 0x00059800，((v>>21)&0x7FF)×0.125，bit19 或 TJ_SEL==3 时 −49 °C（同 k10temp）','每 CCD：0x59800 + ccd_offset + 4·i，bit11 有效，×0.125 − 49','VID：SVI2 0x0005A010，1.550 − 0.00625×code（同 LibreHardwareMonitor）','Zen4/Zen5 是 SVI3 → 显示不可用；走 inpoutx64 映射 MMCONFIG → PCI D0F0 0x60/0x64']),
  dict(title='帧时间 & 依赖', bullets=['帧时间统计：平均帧 / 1% Low / 0.1% Low FPS、p50、p99.9、卡顿点（阈值 max(1.5×中位数, 12 ms)）','AMD 规格最高加速 + PBO +0.2 GHz 目标；72 °C / 1.36 V 建议规则','依赖只要 AMD uProf；inpoutx64 驱动和 DLL 已内置在安装包','开源：MIT · 没做完的都记在 TODO.md 里']),
]

W,H = 1920,1080
def wrap(d, text, font, maxw):
    out=[]; cur=''
    for ch in text:
        if ch == '\n': out.append(cur); cur=''; continue
        if d.textlength(cur+ch, font=font) > maxw: out.append(cur); cur=ch
        else: cur += ch
    if cur: out.append(cur)
    return out

for i,s in enumerate(slides):
    im = Image.new('RGB',(W,H),BG); d = ImageDraw.Draw(im)
    d.rectangle([0,0,W,10], fill=ACC)
    if s.get('kind')=='cover':
        d.text((140, 300), s['title'], font=F(150, True), fill=FG)
        d.text((146, 520), s['sub'], font=F(54), fill=MUT)
        d.text((146, 620), s['foot'], font=F(36), fill=ACC)
    else:
        d.text((100, 70), s['title'], font=F(64, True), fill=FG)
        d.line([100, 170, W-100, 170], fill=BORD, width=2)
        y = 230
        for b in s.get('bullets', []):
            d.ellipse([100, y+16, 118, y+34], fill=ACC)
            for ln in wrap(d, b, F(34), 640):
                d.text((136, y), ln, font=F(34), fill=FG); y += 52
            y += 26
        if s.get('img'):
            p = os.path.join(IMG, s['img'])
            if os.path.exists(p):
                pic = Image.open(p).convert('RGB')
                tw, th = 980, int(980 * pic.height / pic.width)
                if th > 760: th = 760; tw = int(760 * pic.width / pic.height)
                pic = pic.resize((tw, th), Image.LANCZOS)
                x = W - tw - 80; yy = 230
                d.rounded_rectangle([x-10, yy-10, x+tw+10, yy+th+10], radius=16, fill=CARD, outline=BORD, width=2)
                im.paste(pic, (x, yy))
    im.save(os.path.join(OUT, 'slide_%02d.png' % (i+1)))
print('slides png:', len(slides))

prs = Presentation(); prs.slide_width = Inches(13.333); prs.slide_height = Inches(7.5)
blank = prs.slide_layouts[6]
for s in slides:
    sl = prs.slides.add_slide(blank)
    tb = sl.shapes.add_textbox(Inches(0.5), Inches(0.3), Inches(12.3), Inches(0.9))
    tf = tb.text_frame; tf.text = s['title']
    for para in tf.paragraphs:
        for r in para.runs: r.font.size = Pt(36); r.font.bold = True; r.font.color.rgb = RGBColor(23,24,27)
    if s.get('sub'):
        sb = sl.shapes.add_textbox(Inches(0.55), Inches(1.2), Inches(12), Inches(0.6)); sb.text_frame.text = s['sub']
    body = sl.shapes.add_textbox(Inches(0.55), Inches(1.55), Inches(5.2), Inches(5.7))
    tf = body.text_frame; tf.word_wrap = True
    for j,b in enumerate(s.get('bullets', [])):
        p = tf.paragraphs[0] if j==0 else tf.add_paragraph()
        p.text = '· ' + b; p.font.size = Pt(15) if len(b) < 70 else Pt(12)
    if s.get('img'):
        p = os.path.join(IMG, s['img'])
        if os.path.exists(p): sl.shapes.add_picture(p, Inches(5.9), Inches(1.5), width=Inches(7.0))
pptx_path = os.path.join(BASE, 'PerfMonitor-介绍.pptx')
prs.save(pptx_path)
print('pptx saved', pptx_path)
