// Diagnostic replay only. Probe the actual draw with depth disabled, then
// with both depth and face culling disabled. Keep the ID pass untouched.
namespace inventory {
struct Coverage {
    unsigned id;
    GLuint q[2]{};
    bool culled;
    GLint front,face;
};
static bool explain,queries;
static std::vector<Coverage> tests;
static void beginCoverage(){
    tests.clear();
    queries=explain && std::strstr((const char*)glGetString(GL_EXTENSIONS),"GL_EXT_occlusion_query_boolean");
    if(explain)SDL_Log("why queries %d",int(queries));
}
template<class Draw> static void coverage(Draw draw){
    if(!explain || !current)return;
    GLint program;
    glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    GLint loc=glGetUniformLocation(program,"clip"), flip=glGetUniformLocation(program,"flip");
    GLfloat m[16]{},sign=1;
    if(loc>=0)glGetUniformfv(program,loc,m);
    if(flip>=0)glGetUniformfv(program,flip,&sign);
    Coverage c{};
    c.id=current;
    c.culled=glIsEnabled(GL_CULL_FACE);
    glGetIntegerv(GL_FRONT_FACE,&c.front);
    glGetIntegerv(GL_CULL_FACE_MODE,&c.face);
    SDL_Log("why clip %u %d %d %d %d %.0f %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g",
        current,loc,int(c.culled),c.front,c.face,sign,m[0],m[1],m[2],m[3],m[4],m[5],m[6],m[7],m[8],m[9],m[10],m[11],m[12],m[13],m[14],m[15]);
    if(!queries)return;
    GLboolean depth=glIsEnabled(GL_DEPTH_TEST),color[4];
    glGetBooleanv(GL_COLOR_WRITEMASK,color);
    glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
    glDisable(GL_DEPTH_TEST);
    glGenQueriesEXT(2,c.q);
    for(int i=0;i<2;++i){
        if(i)glDisable(GL_CULL_FACE);
        glBeginQueryEXT(GL_ANY_SAMPLES_PASSED_EXT,c.q[i]);
        draw();
        glEndQueryEXT(GL_ANY_SAMPLES_PASSED_EXT);
    }
    if(c.culled)glEnable(GL_CULL_FACE);
    if(depth)glEnable(GL_DEPTH_TEST);
    glColorMask(color[0],color[1],color[2],color[3]);
    tests.push_back(c);
}
static void finishCoverage(){
    for(auto& c:tests){
        GLuint a=0,b=0;
        glGetQueryObjectuivEXT(c.q[0],GL_QUERY_RESULT_EXT,&a);
        glGetQueryObjectuivEXT(c.q[1],GL_QUERY_RESULT_EXT,&b);
        glDeleteQueriesEXT(2,c.q);
        SDL_Log("why samples %u %u %u",c.id,a,b);
    }
    tests.clear();
}
}
