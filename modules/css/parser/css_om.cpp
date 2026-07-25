#include "css_om.h"
#include <iostream>
#include <cstdio>

namespace Quarix::CSS {

    Selector::Specificity Selector::specificity() const {
        Specificity s;
        switch (kind) {
        case SelectorKind::Id:          s.id=1; break;
        case SelectorKind::Class:
        case SelectorKind::Attribute:   s.cls=1; break;
        case SelectorKind::PseudoClass: if(value!="where") s.cls=1; break;
        case SelectorKind::Type:        if(value!="&") s.tag=1; break;
        case SelectorKind::PseudoElement: s.tag=1; break;
        case SelectorKind::Nesting:
        case SelectorKind::Universal:   break;
        case SelectorKind::Compound:
        case SelectorKind::List:
        case SelectorKind::Descendant:
        case SelectorKind::Child:
        case SelectorKind::Adjacent:
        case SelectorKind::Sibling:
            for (auto& p:parts){auto ps=p.specificity();s.id+=ps.id;s.cls+=ps.cls;s.tag+=ps.tag;}
            break;
        }
        return s;
    }

    static std::string combinatorToken(SelectorKind k) {
        switch(k){case SelectorKind::Child:return " > ";case SelectorKind::Adjacent:return " + ";case SelectorKind::Sibling:return " ~ ";default:return " ";}
    }

    std::string Selector::toString() const {
        switch(kind){
        case SelectorKind::Universal:    return "*";
        case SelectorKind::Type:         return value;
        case SelectorKind::Class:        return "."+value;
        case SelectorKind::Id:           return "#"+value;
        case SelectorKind::Nesting:      return "&";
        case SelectorKind::Attribute: {
            std::string out="["+attrName;
            if(!attrOp.empty()){out+=attrOp+"\""+attrValue+"\"";if(attrCaseInsensitive)out+=" i";}
            return out+"]";
        }
        case SelectorKind::PseudoClass:   return ":"+value+(pseudoArg.empty()?"":"("+pseudoArg+")");
        case SelectorKind::PseudoElement: return "::"+value+(pseudoArg.empty()?"":"("+pseudoArg+")");
        case SelectorKind::Compound:{std::string out;for(auto&p:parts)out+=p.toString();return out;}
        case SelectorKind::List:{std::string out;for(size_t i=0;i<parts.size();++i){if(i)out+=", ";out+=parts[i].toString();}return out;}
        case SelectorKind::Descendant:
        case SelectorKind::Child:
        case SelectorKind::Adjacent:
        case SelectorKind::Sibling:
            if(parts.size()==2)return parts[0].toString()+combinatorToken(kind)+parts[1].toString();
            return "";
        }
        return "";
    }

    static std::string colorToString(const CssValue::Color& c){char buf[32];snprintf(buf,sizeof(buf),"rgba(%d,%d,%d,%.2f)",c.r,c.g,c.b,c.a);return buf;}

    static std::string valueToString(const CssValue& v){
        switch(v.kind){
        case CssValueKind::Color:    return v.raw+" ["+colorToString(v.color)+"]";
        case CssValueKind::String:   return "\""+v.raw+"\"";
        case CssValueKind::Url:      return "url("+v.raw+")";
        case CssValueKind::Function:{std::string out=v.funcName+"(";for(size_t i=0;i<v.funcArgs.size();++i){if(i)out+=", ";out+=valueToString(v.funcArgs[i]);}return out+")";}
        case CssValueKind::List:{std::string out;for(size_t i=0;i<v.list.size();++i){if(i)out+=v.isCommaList?", ":" ";out+=valueToString(v.list[i]);}return out;}
        default: return v.raw;
        }
    }

    void dumpRule(const CssRule& rule, int indent) {
        std::string pad(indent*2,' ');
        switch(rule.kind){
        case CssRule::Kind::Style:{
            std::string sel;for(size_t i=0;i<rule.selectors.size();++i){if(i)sel+=", ";sel+=rule.selectors[i].toString();}
            std::cout<<pad<<sel<<" {\n";
            for(auto&d:rule.declarations)std::cout<<pad<<"  "<<d.property<<": "<<valueToString(d.value)<<(d.important?" !important":"")<<";\n";
            for(auto&c:rule.children)dumpRule(c,indent+1);
            std::cout<<pad<<"}\n";break;}
        case CssRule::Kind::AtImport:  std::cout<<pad<<"@import "<<rule.importUrl<<";\n";break;
        case CssRule::Kind::AtCharset: std::cout<<pad<<"@charset "<<rule.atCondition<<";\n";break;
        case CssRule::Kind::AtLayer:
            if(rule.children.empty()&&!rule.layerNames.empty()){std::cout<<pad<<"@layer ";for(size_t i=0;i<rule.layerNames.size();++i){if(i)std::cout<<", ";std::cout<<rule.layerNames[i];}std::cout<<";\n";}
            else{std::cout<<pad<<"@layer "<<rule.atCondition<<" {\n";for(auto&c:rule.children)dumpRule(c,indent+1);std::cout<<pad<<"}\n";}
            break;
        case CssRule::Kind::AtKeyframes:
            std::cout<<pad<<"@keyframes "<<rule.keyframesName<<" {\n";for(auto&c:rule.children)dumpRule(c,indent+1);std::cout<<pad<<"}\n";break;
        case CssRule::Kind::AtFontFace:
            std::cout<<pad<<"@font-face {\n";for(auto&d:rule.declarations)std::cout<<pad<<"  "<<d.property<<": "<<valueToString(d.value)<<";\n";std::cout<<pad<<"}\n";break;
        default:
            std::cout<<pad<<"@"<<rule.atName<<" "<<rule.atCondition<<" {\n";
            for(auto&d:rule.declarations)std::cout<<pad<<"  "<<d.property<<": "<<valueToString(d.value)<<";\n";
            for(auto&c:rule.children)dumpRule(c,indent+1);
            std::cout<<pad<<"}\n";break;
        }
    }

    void dumpStyleSheet(const StyleSheet& sheet){for(auto&r:sheet.rules)dumpRule(r,0);}

} // namespace Quarix::CSS
