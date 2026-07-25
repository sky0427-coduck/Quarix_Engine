#include "layout_engine.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <sstream>

namespace Quarix::Layout {

void LayoutBox::dump(int indent) const {
    std::string pad(indent*2,' ');
    if(isTextNode){std::cout<<pad<<"[TEXT] \""<<text.substr(0,40)<<"\" @("<<x<<","<<y<<") "<<width<<"x"<<height<<"\n";return;}
    const char* tag=node?node->tagName.c_str():"(anon)";
    std::cout<<pad<<"<"<<tag<<"> @("<<x<<","<<y<<") "<<width<<"x"<<height<<"\n";
    for(auto&c:children)c->dump(indent+1);
}

float LayoutEngine::resolveLen(const CSS::LengthValue& lv, float parentPx, float fontPx, bool) const {
    return lv.resolve(parentPx, fontPx, m_rootFontPx, m_vpW, m_vpH);
}

LayoutEngine::BoxMetrics LayoutEngine::resolveMetrics(const ComputedStyle& s, float pw, float ph, float fp) const {
    BoxMetrics m;
    m.marginTop    = s.margin[0].isAuto()?0.f:resolveLen(s.margin[0],ph,fp);
    m.marginRight  = s.margin[1].isAuto()?0.f:resolveLen(s.margin[1],pw,fp);
    m.marginBottom = s.margin[2].isAuto()?0.f:resolveLen(s.margin[2],ph,fp);
    m.marginLeft   = s.margin[3].isAuto()?0.f:resolveLen(s.margin[3],pw,fp);
    m.paddingTop   = resolveLen(s.padding[0],ph,fp);m.paddingRight =resolveLen(s.padding[1],pw,fp);
    m.paddingBottom= resolveLen(s.padding[2],ph,fp);m.paddingLeft  =resolveLen(s.padding[3],pw,fp);
    m.borderTop=s.borderWidth[0];m.borderRight=s.borderWidth[1];m.borderBottom=s.borderWidth[2];m.borderLeft=s.borderWidth[3];
    return m;
}

float LayoutEngine::estimateTextWidth(const std::string& text, float fontSize, bool bold) const {
    float charW=fontSize*(bold?0.62f:0.55f);int count=0;
    for(size_t i=0;i<text.size();){unsigned char c=(unsigned char)text[i];int bytes=(c<0x80)?1:(c<0xE0)?2:(c<0xF0)?3:4;if(bytes>=3)charW=fontSize;count++;i+=bytes;}
    return charW*count;
}

std::vector<std::string> LayoutEngine::splitWords(const std::string& text) {
    std::vector<std::string> words;std::istringstream iss(text);std::string w;while(iss>>w)words.push_back(w);return words;
}

std::unique_ptr<LayoutBox> LayoutEngine::createBox(const HTML::Node* node, const StyleMap& sm, const ComputedStyle* ps) {
    if(!node)return nullptr;
    auto box=std::make_unique<LayoutBox>();box->node=node;
    if(node->type==HTML::NodeType::Text){box->isTextNode=true;box->text=node->textContent;if(ps)box->style=*ps;return box;}
    if(node->type==HTML::NodeType::RawText)return nullptr;
    if(!node->isElement())return nullptr;
    auto it=sm.find(node);if(it!=sm.end())box->style=it->second;else if(ps)box->style=*ps;
    if(box->style.display==ComputedStyle::Display::None)return nullptr;
    if(!box->style.visibility)return nullptr;
    for(auto&child:node->children){auto cb=createBox(child.get(),sm,&box->style);if(cb)box->children.push_back(std::move(cb));}
    return box;
}

float LayoutEngine::layoutInline(LayoutBox* box, float availW, const StyleMap& sm) {
    float curX=box->contentX,curY=box->contentY;
    float lineH=box->style.fontSize*box->style.lineHeight,lineMax=lineH,totalH=0.f;
    for(auto&child:box->children){
        if(!child)continue;
        if(child->isTextNode){
            auto words=splitWords(child->text);if(words.empty()){curX+=box->style.fontSize*0.3f;continue;}
            float fs=child->style.fontSize>0?child->style.fontSize:box->style.fontSize;bool bold=child->style.fontBold;float spaceW=fs*0.3f;
            for(auto&word:words){
                float ww=estimateTextWidth(word,fs,bold);
                if(curX+ww>box->contentX+availW&&curX>box->contentX){curY+=lineH;totalH+=lineH;curX=box->contentX;lineH=fs*child->style.lineHeight;}
                child->x=curX;child->y=curY;child->width=ww;child->height=fs;curX+=ww+spaceW;lineMax=std::max(lineMax,fs*child->style.lineHeight);
            }
        } else if(child->style.display==ComputedStyle::Display::Inline||child->style.display==ComputedStyle::Display::InlineBlock){
            float w=child->width>0?child->width:availW;
            if(curX+w>box->contentX+availW&&curX>box->contentX){curY+=lineH;totalH+=lineH;curX=box->contentX;}
            child->x=curX;child->y=curY;curX+=w;
        } else {
            if(curX>box->contentX){curY+=lineH;totalH+=lineH;curX=box->contentX;}
            float cfp=child->style.fontSize;auto cm=resolveMetrics(child->style,availW,0.f,cfp);
            curY+=cm.marginTop;child->x=box->contentX+cm.marginLeft;child->y=curY;
            float ch=layoutBlock(child.get(),availW-cm.marginLeft-cm.marginRight,9999.f,sm);
            if(child->style.height.isAuto())child->height=ch;
            curY+=child->height+cm.marginBottom;totalH+=cm.marginTop+child->height+cm.marginBottom;
        }
    }
    totalH+=lineH;return totalH;
}

float LayoutEngine::layoutBlock(LayoutBox* box, float availW, float availH, const StyleMap& sm) {
    float fp=box->style.fontSize;auto m=resolveMetrics(box->style,availW,availH,fp);
    float myW;
    if(box->style.width.isAuto())myW=availW-m.marginLeft-m.marginRight;
    else{myW=resolveLen(box->style.width,availW,fp);myW+=m.paddingLeft+m.paddingRight+m.borderLeft+m.borderRight;}
    if(!box->style.maxWidth.isNone()&&!box->style.maxWidth.isAuto()){float mx=resolveLen(box->style.maxWidth,availW,fp);myW=std::min(myW,mx+m.paddingLeft+m.paddingRight+m.borderLeft+m.borderRight);}
    {float mn=resolveLen(box->style.minWidth,availW,fp);if(mn>0)myW=std::max(myW,mn+m.paddingLeft+m.paddingRight+m.borderLeft+m.borderRight);}
    box->width=myW;
    float cw=std::max(myW-m.paddingLeft-m.paddingRight-m.borderLeft-m.borderRight,0.f);
    box->contentX=box->x+m.borderLeft+m.paddingLeft;box->contentY=box->y+m.borderTop+m.paddingTop;box->contentWidth=cw;
    float curY=box->contentY,prevMB=0.f;
    bool hasInline=false;
    for(auto&child:box->children){if(!child)continue;if(child->isTextNode){bool allSp=true;for(char c:child->text)if(c!=' '&&c!='\t'&&c!='\n'&&c!='\r'){allSp=false;break;}if(!allSp){hasInline=true;break;}}else if(child->style.display==ComputedStyle::Display::Inline||child->style.display==ComputedStyle::Display::InlineBlock){hasInline=true;break;}}
    if(hasInline){
        box->contentX=box->x+m.borderLeft+m.paddingLeft;
        float ih=layoutInline(box,cw,sm);curY=box->contentY+ih;
    } else {
        for(auto&child:box->children){
            if(!child)continue;
            float cfp=child->style.fontSize;auto cm=resolveMetrics(child->style,cw,availH,cfp);
            float mt=cm.marginTop;if(prevMB>0&&mt>0)mt=std::max(mt,prevMB)-prevMB;
            curY+=mt;
            if(child->style.position==ComputedStyle::Position::Absolute||child->style.position==ComputedStyle::Position::Fixed){
                child->y=box->contentY;child->x=box->contentX;
                if(child->style.position==ComputedStyle::Position::Fixed){child->x=0;child->y=0;}
                child->x+=cm.marginLeft;
                if(!child->style.left.isAuto())child->x+=resolveLen(child->style.left,cw,cfp);
                if(!child->style.top.isAuto())child->y+=resolveLen(child->style.top,availH,cfp);
                float ch=child->style.display==ComputedStyle::Display::Flex?layoutFlex(child.get(),cw,availH,sm):layoutBlock(child.get(),cw,availH,sm);
                if(child->style.height.isAuto())child->height=ch;continue;
            }
            child->x=box->contentX+cm.marginLeft;child->y=curY;
            if(child->style.position==ComputedStyle::Position::Relative){if(!child->style.left.isAuto())child->x+=resolveLen(child->style.left,cw,cfp);if(!child->style.top.isAuto())child->y+=resolveLen(child->style.top,availH,cfp);}
            float caw=cw-cm.marginLeft-cm.marginRight;
            float ch=child->style.display==ComputedStyle::Display::Flex?layoutFlex(child.get(),caw,availH,sm):layoutBlock(child.get(),caw,availH,sm);
            if(child->style.height.isAuto())child->height=ch;
            else{float sh=resolveLen(child->style.height,availH,cfp);child->height=sh+cm.paddingTop+cm.paddingBottom+cm.borderTop+cm.borderBottom;}
            curY+=child->height+cm.marginBottom;prevMB=cm.marginBottom;
        }
    }
    float contentH=curY-box->contentY;box->contentHeight=std::max(contentH,0.f);
    float totalH;
    if(!box->style.height.isAuto()){float sh=resolveLen(box->style.height,availH,fp);box->height=sh+m.paddingTop+m.paddingBottom+m.borderTop+m.borderBottom;totalH=box->height+m.marginTop+m.marginBottom;}
    else{box->height=box->contentHeight+m.paddingTop+m.paddingBottom+m.borderTop+m.borderBottom;totalH=box->height+m.marginTop+m.marginBottom;}
    return totalH;
}

float LayoutEngine::layoutFlex(LayoutBox* box, float availW, float availH, const StyleMap& sm) {
    float fp=box->style.fontSize;auto m=resolveMetrics(box->style,availW,availH,fp);
    float myW=box->style.width.isAuto()?availW-m.marginLeft-m.marginRight:resolveLen(box->style.width,availW,fp)+m.paddingLeft+m.paddingRight+m.borderLeft+m.borderRight;
    box->width=myW;
    float cw=myW-m.paddingLeft-m.paddingRight-m.borderLeft-m.borderRight;
    float chA=!box->style.height.isAuto()?resolveLen(box->style.height,availH,fp):availH;
    box->contentX=box->x+m.borderLeft+m.paddingLeft;box->contentY=box->y+m.borderTop+m.paddingTop;box->contentWidth=cw;
    bool isRow=(box->style.flexDirection==ComputedStyle::FlexDirection::Row);
    float tg=0.f;for(auto&c:box->children)if(c)tg+=c->style.flexGrow;
    float fu=0.f;std::vector<float>cs;
    for(auto&c:box->children){if(!c){cs.push_back(0);continue;}float sz=isRow?(c->style.width.isAuto()?0.f:resolveLen(c->style.width,cw,fp)):(c->style.height.isAuto()?0.f:resolveLen(c->style.height,chA,fp));cs.push_back(sz);if(c->style.flexGrow==0)fu+=sz;}
    float fs=(isRow?cw:chA)-fu;
    float cur=isRow?box->contentX:box->contentY;
    for(size_t i=0;i<box->children.size();++i){auto&c=box->children[i];if(!c)continue;float sz=cs[i];if(c->style.flexGrow>0&&tg>0)sz+=fs*(c->style.flexGrow/tg);sz=std::max(sz,0.f);
        if(isRow){c->x=cur;c->y=box->contentY;c->width=sz;c->height=chA;layoutBlock(c.get(),sz,chA,sm);cur+=sz;}
        else{c->x=box->contentX;c->y=cur;c->width=cw;c->height=sz;layoutBlock(c.get(),cw,sz,sm);cur+=sz;}}
    float totalH;
    if(!box->style.height.isAuto()){box->height=chA+m.paddingTop+m.paddingBottom+m.borderTop+m.borderBottom;totalH=box->height+m.marginTop+m.marginBottom;}
    else{float uh=isRow?chA:cur-box->contentY;box->height=uh+m.paddingTop+m.paddingBottom+m.borderTop+m.borderBottom;totalH=box->height+m.marginTop+m.marginBottom;}
    box->contentHeight=box->height-m.paddingTop-m.paddingBottom-m.borderTop-m.borderBottom;
    return totalH;
}

std::unique_ptr<LayoutBox> LayoutEngine::build(const HTML::Document* doc, const StyleMap& sm) {
    if(!doc)return nullptr;
    const HTML::Node* htmlEl=nullptr;
    for(auto&c:doc->children)if(c->isElement()&&c->tagName=="html"){htmlEl=c.get();break;}
    if(!htmlEl)htmlEl=doc;
    auto it=sm.find(htmlEl);const ComputedStyle*rs=it!=sm.end()?&it->second:nullptr;
    auto root=createBox(htmlEl,sm,rs);if(!root)return nullptr;
    root->x=0;root->y=0;
    if(root->style.display==ComputedStyle::Display::Flex)layoutFlex(root.get(),m_vpW,m_vpH,sm);
    else layoutBlock(root.get(),m_vpW,m_vpH,sm);
    return root;
}

} // namespace Quarix::Layout
