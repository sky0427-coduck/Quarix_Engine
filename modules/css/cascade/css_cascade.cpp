#include "css_cascade.h"
#include "../parser/css_parser.h"
#include <algorithm>
#include <functional>
#include <sstream>
#include <cctype>
#include <cmath>
#include <unordered_map>

namespace Quarix::CSS {

ComputedStyle uaDefaultStyle(const std::string& tag) {
    ComputedStyle s;
    s.display = ComputedStyle::Display::Block;
    if(tag=="head"||tag=="meta"||tag=="link"||tag=="title"||tag=="script"||tag=="style"||tag=="noscript")
        s.display=ComputedStyle::Display::None;
    else if(tag=="span"||tag=="a"||tag=="em"||tag=="strong"||tag=="b"||tag=="i"||
            tag=="small"||tag=="sub"||tag=="sup"||tag=="label"||tag=="abbr"||
            tag=="cite"||tag=="code"||tag=="kbd"||tag=="samp"||tag=="var"||
            tag=="s"||tag=="u"||tag=="mark"||tag=="q")
        s.display=ComputedStyle::Display::Inline;
    else if(tag=="img") s.display=ComputedStyle::Display::InlineBlock;
    else if(tag=="li")  s.display=ComputedStyle::Display::ListItem;
    auto setH=[&](float sz,float mv){s.fontSize=sz;s.fontBold=true;s.margin[0]=LengthValue::px(mv);s.margin[2]=LengthValue::px(mv);};
    if(tag=="h1")setH(32.f,10.f);else if(tag=="h2")setH(24.f,8.f);else if(tag=="h3")setH(20.f,6.f);
    else if(tag=="h4")setH(16.f,5.f);else if(tag=="h5")setH(13.f,4.f);else if(tag=="h6")setH(11.f,4.f);
    if(tag=="p"){s.margin[0]=LengthValue::px(14.f);s.margin[2]=LengthValue::px(14.f);}
    if(tag=="blockquote"){s.margin[0]=LengthValue::px(12.f);s.margin[2]=LengthValue::px(12.f);s.margin[1]=LengthValue::px(40.f);s.margin[3]=LengthValue::px(40.f);}
    if(tag=="ul"||tag=="ol"){s.padding[3]=LengthValue::px(40.f);s.margin[0]=LengthValue::px(14.f);s.margin[2]=LengthValue::px(14.f);}
    if(tag=="body"){for(int i=0;i<4;i++)s.margin[i]=LengthValue::px(8.f);}
    if(tag=="strong"||tag=="b")s.fontBold=true;
    if(tag=="em"||tag=="i")s.fontItalic=true;
    if(tag=="code"||tag=="kbd"||tag=="samp"||tag=="pre")s.fontFamily="monospace";
    if(tag=="small")s.fontSize=13.f;
    if(tag=="pre"){s.margin[0]=LengthValue::px(14.f);s.margin[2]=LengthValue::px(14.f);}
    if(tag=="hr"){s.borderWidth[0]=1.f;s.borderColor={0x88,0x88,0x88,1.f};s.margin[0]=LengthValue::px(8.f);s.margin[2]=LengthValue::px(8.f);}
    return s;
}

LengthValue CascadeEngine::parseLength(const CssValue& v) const {
    if(v.kind==CssValueKind::Length){
        std::string u=v.unit;for(char&c:u)c=(char)std::tolower((unsigned char)c);
        if(u=="px")return LengthValue::px((float)v.number);
        if(u=="em")return LengthValue::em((float)v.number);
        if(u=="rem")return{LengthValue::Unit::Rem,(float)v.number};
        if(u=="%")return LengthValue::pct((float)v.number);
        if(u=="vh")return{LengthValue::Unit::Vh,(float)v.number};
        if(u=="vw")return{LengthValue::Unit::Vw,(float)v.number};
        if(u=="pt")return LengthValue::px((float)v.number*1.333f);
        return LengthValue::px((float)v.number);
    }
    if(v.kind==CssValueKind::Number&&v.number==0.0)return LengthValue::zero();
    return LengthValue::auto_();
}
LengthValue CascadeEngine::parseLengthOrAuto(const CssValue& v) const {
    std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);
    if(kw=="auto")return LengthValue::auto_();if(kw=="none")return LengthValue::none_();
    return parseLength(v);
}
CssValue::Color CascadeEngine::resolveColor(const CssValue& v) const {
    if(v.kind==CssValueKind::Color)return v.color;
    if(v.kind==CssValueKind::Keyword){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);if(kw=="transparent")return{0,0,0,0.f};}
    return{0,0,0,1.f};
}

template<typename Fn>
static void expandBox4(const CssValue& v, std::array<LengthValue,4>& out, Fn fn) {
    if(v.kind==CssValueKind::List&&!v.isCommaList){
        auto&lst=v.list;size_t n=lst.size();
        if(n==1){auto r=fn(lst[0]);for(int i=0;i<4;i++)out[i]=r;}
        else if(n==2){out[0]=out[2]=fn(lst[0]);out[1]=out[3]=fn(lst[1]);}
        else if(n==3){out[0]=fn(lst[0]);out[1]=out[3]=fn(lst[1]);out[2]=fn(lst[2]);}
        else{out[0]=fn(lst[0]);out[1]=fn(lst[1]);out[2]=fn(lst[2]);out[3]=fn(lst[3]);}
    }else{auto r=fn(v);for(int i=0;i<4;i++)out[i]=r;}
}
void CascadeEngine::applyMarginShorthand(const CssValue& v, std::array<LengthValue,4>& out) const { expandBox4(v,out,[&](const CssValue&x){return parseLengthOrAuto(x);}); }
void CascadeEngine::applyPaddingShorthand(const CssValue& v, std::array<LengthValue,4>& out) const { expandBox4(v,out,[&](const CssValue&x){return parseLength(x);}); }
void CascadeEngine::applyBorderShorthand(const CssValue& v, ComputedStyle& style) const {
    auto ex=[&](const CssValue&c){if(c.kind==CssValueKind::Length){float w=(float)c.number;for(int i=0;i<4;i++)style.borderWidth[i]=w;}else if(c.kind==CssValueKind::Color)style.borderColor=c.color;};
    if(v.kind==CssValueKind::List&&!v.isCommaList){for(auto&item:v.list)ex(item);}else ex(v);
}

void CascadeEngine::applyDeclaration(const CssDeclaration& decl, ComputedStyle& style, float parentFontSize) const {
    const auto&p=decl.property;const auto&v=decl.value;
    if(p=="color"){style.color=resolveColor(v);}
    else if(p=="background-color"){style.backgroundColor=resolveColor(v);style.hasBackground=true;}
    else if(p=="background"){if(v.kind==CssValueKind::Color||v.kind==CssValueKind::Keyword){style.backgroundColor=resolveColor(v);style.hasBackground=(v.raw!="transparent"&&v.raw!="none");}}
    else if(p=="border-color"){style.borderColor=resolveColor(v);}
    else if(p=="font-size"){
        std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);
        if(kw=="xx-small")style.fontSize=9.f;else if(kw=="x-small")style.fontSize=10.f;
        else if(kw=="small")style.fontSize=13.f;else if(kw=="medium")style.fontSize=16.f;
        else if(kw=="large")style.fontSize=18.f;else if(kw=="x-large")style.fontSize=24.f;
        else if(kw=="xx-large")style.fontSize=32.f;else if(kw=="smaller")style.fontSize=parentFontSize*0.85f;
        else if(kw=="larger")style.fontSize=parentFontSize*1.2f;
        else{auto lv=parseLength(v);style.fontSize=lv.resolve(parentFontSize,parentFontSize,m_rootFont,m_vpW,m_vpH);}
    }
    else if(p=="font-family"){style.fontFamily=v.raw;}
    else if(p=="font-weight"){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);style.fontBold=(kw=="bold"||kw=="bolder"||v.number>=600);}
    else if(p=="font-style"){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);style.fontItalic=(kw=="italic"||kw=="oblique");}
    else if(p=="font"){if(v.kind==CssValueKind::List||v.kind==CssValueKind::Length){std::function<void(const CssValue&)>sc=[&](const CssValue&cv){if(cv.kind==CssValueKind::Length){auto lv=parseLength(cv);style.fontSize=lv.resolve(parentFontSize,parentFontSize,m_rootFont);}else if(cv.kind==CssValueKind::List){for(auto&i:cv.list)sc(i);}};sc(v);}}
    else if(p=="line-height"){if(v.kind==CssValueKind::Number)style.lineHeight=(float)v.number;else{auto lv=parseLength(v);if(!lv.isAuto())style.lineHeight=lv.value/style.fontSize;}}
    else if(p=="text-align"){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);if(kw=="center")style.textAlign=ComputedStyle::TextAlign::Center;else if(kw=="right")style.textAlign=ComputedStyle::TextAlign::Right;else if(kw=="justify")style.textAlign=ComputedStyle::TextAlign::Justify;else style.textAlign=ComputedStyle::TextAlign::Left;}
    else if(p=="width")style.width=parseLengthOrAuto(v);
    else if(p=="height")style.height=parseLengthOrAuto(v);
    else if(p=="min-width")style.minWidth=parseLength(v);
    else if(p=="max-width")style.maxWidth=parseLengthOrAuto(v);
    else if(p=="margin")applyMarginShorthand(v,style.margin);
    else if(p=="margin-top")style.margin[0]=parseLengthOrAuto(v);
    else if(p=="margin-right")style.margin[1]=parseLengthOrAuto(v);
    else if(p=="margin-bottom")style.margin[2]=parseLengthOrAuto(v);
    else if(p=="margin-left")style.margin[3]=parseLengthOrAuto(v);
    else if(p=="padding")applyPaddingShorthand(v,style.padding);
    else if(p=="padding-top")style.padding[0]=parseLength(v);
    else if(p=="padding-right")style.padding[1]=parseLength(v);
    else if(p=="padding-bottom")style.padding[2]=parseLength(v);
    else if(p=="padding-left")style.padding[3]=parseLength(v);
    else if(p=="border")applyBorderShorthand(v,style);
    else if(p=="border-width"){auto lv=parseLength(v);float w=lv.value;for(int i=0;i<4;i++)style.borderWidth[i]=w;}
    else if(p=="border-top-width")style.borderWidth[0]=parseLength(v).value;
    else if(p=="border-right-width")style.borderWidth[1]=parseLength(v).value;
    else if(p=="border-bottom-width")style.borderWidth[2]=parseLength(v).value;
    else if(p=="border-left-width")style.borderWidth[3]=parseLength(v).value;
    else if(p=="border-top"||p=="border-right"||p=="border-bottom"||p=="border-left")applyBorderShorthand(v,style);
    else if(p=="display"){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);if(kw=="block")style.display=ComputedStyle::Display::Block;else if(kw=="inline")style.display=ComputedStyle::Display::Inline;else if(kw=="inline-block")style.display=ComputedStyle::Display::InlineBlock;else if(kw=="none")style.display=ComputedStyle::Display::None;else if(kw=="flex")style.display=ComputedStyle::Display::Flex;else if(kw=="grid")style.display=ComputedStyle::Display::Grid;else if(kw=="list-item")style.display=ComputedStyle::Display::ListItem;}
    else if(p=="position"){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);if(kw=="relative")style.position=ComputedStyle::Position::Relative;else if(kw=="absolute")style.position=ComputedStyle::Position::Absolute;else if(kw=="fixed")style.position=ComputedStyle::Position::Fixed;else if(kw=="sticky")style.position=ComputedStyle::Position::Sticky;else style.position=ComputedStyle::Position::Static;}
    else if(p=="top")style.top=parseLengthOrAuto(v);
    else if(p=="right")style.right=parseLengthOrAuto(v);
    else if(p=="bottom")style.bottom=parseLengthOrAuto(v);
    else if(p=="left")style.left=parseLengthOrAuto(v);
    else if(p=="z-index")style.zIndex=(int)v.number;
    else if(p=="opacity")style.opacity=std::clamp((float)v.number,0.f,1.f);
    else if(p=="visibility"){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);style.visibility=(kw!="hidden"&&kw!="collapse");}
    else if(p=="overflow"){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);if(kw=="hidden")style.overflow=ComputedStyle::Overflow::Hidden;else if(kw=="scroll")style.overflow=ComputedStyle::Overflow::Scroll;else if(kw=="auto")style.overflow=ComputedStyle::Overflow::Auto;else style.overflow=ComputedStyle::Overflow::Visible;}
    else if(p=="flex-direction"){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);style.flexDirection=(kw=="column")?ComputedStyle::FlexDirection::Column:ComputedStyle::FlexDirection::Row;}
    else if(p=="align-items"){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);if(kw=="flex-start"||kw=="start")style.alignItems=ComputedStyle::AlignItems::FlexStart;else if(kw=="flex-end"||kw=="end")style.alignItems=ComputedStyle::AlignItems::FlexEnd;else if(kw=="center")style.alignItems=ComputedStyle::AlignItems::Center;else style.alignItems=ComputedStyle::AlignItems::Stretch;}
    else if(p=="justify-content"){std::string kw=v.raw;for(char&c:kw)c=(char)std::tolower((unsigned char)c);if(kw=="flex-end"||kw=="end")style.justifyContent=ComputedStyle::JustifyContent::FlexEnd;else if(kw=="center")style.justifyContent=ComputedStyle::JustifyContent::Center;else if(kw=="space-between")style.justifyContent=ComputedStyle::JustifyContent::SpaceBetween;else if(kw=="space-around")style.justifyContent=ComputedStyle::JustifyContent::SpaceAround;else style.justifyContent=ComputedStyle::JustifyContent::FlexStart;}
    else if(p=="flex-grow")style.flexGrow=(float)v.number;
    else if(p=="flex"){if(v.kind==CssValueKind::Number)style.flexGrow=(float)v.number;}
}

bool CascadeEngine::matchesSelector(const Selector& sel, const HTML::Node* node) const {
    if(!node||!node->isElement())return false;
    switch(sel.kind){
    case SelectorKind::Universal: return true;
    case SelectorKind::Type:      return node->tagName==sel.value;
    case SelectorKind::Id:        return node->getAttribute("id")==sel.value;
    case SelectorKind::Class:{const std::string&cls=node->getAttribute("class");if(cls.empty())return false;std::istringstream iss(cls);std::string tok;while(iss>>tok)if(tok==sel.value)return true;return false;}
    case SelectorKind::Attribute:{
        if(!node->hasAttribute(sel.attrName))return false;
        if(sel.attrOp.empty())return true;
        std::string val=node->getAttribute(sel.attrName),sv=sel.attrValue;
        if(sel.attrCaseInsensitive){for(char&c:val)c=(char)std::tolower((unsigned char)c);for(char&c:sv)c=(char)std::tolower((unsigned char)c);}
        if(sel.attrOp=="=")return val==sv;
        if(sel.attrOp=="~="){std::istringstream iss(val);std::string t;while(iss>>t)if(t==sv)return true;return false;}
        if(sel.attrOp=="|=")return val==sv||(val.size()>sv.size()&&val.substr(0,sv.size())==sv&&val[sv.size()]=='-');
        if(sel.attrOp=="^=")return val.size()>=sv.size()&&val.substr(0,sv.size())==sv;
        if(sel.attrOp=="$=")return val.size()>=sv.size()&&val.substr(val.size()-sv.size())==sv;
        if(sel.attrOp=="*=")return val.find(sv)!=std::string::npos;
        return false;}
    case SelectorKind::PseudoClass:{
        std::string pv=sel.value;for(char&c:pv)c=(char)std::tolower((unsigned char)c);
        if(pv=="root")return node->tagName=="html";
        if(pv=="link"||pv=="hover"||pv=="focus"||pv=="active"||pv=="visited")return false;
        if(pv=="first-child")return node->parent&&!node->parent->children.empty()&&node->parent->children.front().get()==node;
        if(pv=="last-child")return node->parent&&!node->parent->children.empty()&&node->parent->children.back().get()==node;
        if(pv=="not"&&!sel.pseudoArg.empty()){if(sel.pseudoArg[0]=='.')return node->getAttribute("class").find(sel.pseudoArg.substr(1))==std::string::npos;if(sel.pseudoArg[0]=='#')return node->getAttribute("id")!=sel.pseudoArg.substr(1);return node->tagName!=sel.pseudoArg;}
        return false;}
    case SelectorKind::PseudoElement: return false;
    case SelectorKind::Nesting: return false;
    case SelectorKind::Compound:{for(auto&p:sel.parts)if(!matchesSelector(p,node))return false;return true;}
    case SelectorKind::List:{for(auto&p:sel.parts)if(matchesSelector(p,node))return true;return false;}
    case SelectorKind::Descendant:{if(sel.parts.size()<2||!matchesSelector(sel.parts[1],node))return false;const HTML::Node*anc=node->parent;while(anc){if(matchesSelector(sel.parts[0],anc))return true;anc=anc->parent;}return false;}
    case SelectorKind::Child:{if(sel.parts.size()<2||!matchesSelector(sel.parts[1],node))return false;return node->parent&&matchesSelector(sel.parts[0],node->parent);}
    case SelectorKind::Adjacent:{if(sel.parts.size()<2||!matchesSelector(sel.parts[1],node))return false;if(!node->parent)return false;const HTML::Node*prev=nullptr;for(auto&sib:node->parent->children){if(sib.get()==node)break;if(sib->isElement())prev=sib.get();}return prev&&matchesSelector(sel.parts[0],prev);}
    case SelectorKind::Sibling:{if(sel.parts.size()<2||!matchesSelector(sel.parts[1],node))return false;if(!node->parent)return false;for(auto&sib:node->parent->children){if(sib.get()==node)break;if(sib->isElement()&&matchesSelector(sel.parts[0],sib.get()))return true;}return false;}
    }
    return false;
}

void CascadeEngine::walkRule(const CssRule& rule, const HTML::Node* node, int& order, std::vector<MatchedRule>& out) const {
    if(rule.kind==CssRule::Kind::Style){for(auto&sel:rule.selectors){if(matchesSelector(sel,node)){auto spec=sel.specificity();for(auto&decl:rule.declarations)out.push_back({&decl,spec,decl.important,order++});break;}}for(auto&child:rule.children)walkRule(child,node,order,out);}
    else if(rule.kind==CssRule::Kind::AtMedia||rule.kind==CssRule::Kind::AtSupports||rule.kind==CssRule::Kind::AtLayer||rule.kind==CssRule::Kind::AtContainer){for(auto&child:rule.children)walkRule(child,node,order,out);}
}
void CascadeEngine::collectMatchingRules(const HTML::Node* node, const std::vector<StyleSheet>& sheets, std::vector<MatchedRule>& out) const {
    int order=0;for(auto&sheet:sheets)for(auto&rule:sheet.rules)walkRule(rule,node,order,out);
}
void CascadeEngine::inherit(ComputedStyle& style, const ComputedStyle& parent) const {
    style.color=parent.color;style.fontSize=parent.fontSize;style.fontFamily=parent.fontFamily;
    style.fontBold=parent.fontBold;style.fontItalic=parent.fontItalic;style.textAlign=parent.textAlign;style.lineHeight=parent.lineHeight;
}

ComputedStyle CascadeEngine::compute(const HTML::Node* node, const std::vector<StyleSheet>& sheets, const ComputedStyle* parent) {
    if(!node||!node->isElement()){ComputedStyle s;if(parent)inherit(s,*parent);return s;}
    ComputedStyle style=uaDefaultStyle(node->tagName);
    if(parent)inherit(style,*parent);
    float parentFontPx=parent?parent->fontSize:16.f;
    std::vector<MatchedRule>rules;collectMatchingRules(node,sheets,rules);
    std::stable_sort(rules.begin(),rules.end(),[](const MatchedRule&a,const MatchedRule&b){if(a.important!=b.important)return!a.important;if(a.specificity<b.specificity)return true;if(b.specificity<a.specificity)return false;return a.order<b.order;});
    for(auto&mr:rules)if(mr.decl)applyDeclaration(*mr.decl,style,parentFontPx);
    // 인라인 style="" (CssParser의 검증된 파서를 재사용 - named color/함수 등 전부 지원)
    std::string inlineCss=node->getAttribute("style");
    if(!inlineCss.empty()){
        CssParser inlineParser;
        auto inlineDecls=inlineParser.parseInlineDeclarations(inlineCss);
        for(auto&d:inlineDecls)applyDeclaration(d,style,parentFontPx);
    }
    return style;
}

CascadeEngine::StyleMap CascadeEngine::buildStyleMap(const HTML::Document* doc, const std::vector<StyleSheet>& sheets) {
    StyleMap map;if(!doc)return map;
    std::function<void(const HTML::Node*,const ComputedStyle*)>walk;
    walk=[&](const HTML::Node*node,const ComputedStyle*parent){
        if(!node)return;ComputedStyle cs;
        if(node->isElement()){cs=compute(node,sheets,parent);map[node]=cs;}
        else if(parent)cs=*parent;
        for(auto&child:node->children)walk(child.get(),node->isElement()?&map[node]:parent);
    };
    walk(doc,nullptr);return map;
}

} // namespace Quarix::CSS
