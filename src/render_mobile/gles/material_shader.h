#pragma once
#include "platform/material_probe.h"
#include <string>
namespace island::matprobe {
inline std::string shade(bool layered){
    const char* tex=layered?"image0":"image";
    const char* uv=layered?"coord0":"coord";
    std::string src="precision mediump float; varying lowp vec4 diffuse;";
    if(active==colour)return src+"void main(){gl_FragColor=diffuse;}";
    src+="varying mediump vec2 "+std::string(uv)+";uniform sampler2D "+tex+";";
    return src+"void main(){gl_FragColor=texture2D("+tex+","+uv+")"+(active==modulate?"*diffuse":"")+";}";
}
}
