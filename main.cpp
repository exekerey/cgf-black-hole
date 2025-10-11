#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <cmath>
using namespace glm;

int width=900,height=700;
float camYaw=0.0f,camPitch=0.4f,camZoom=6.0f,lastX=0,lastY=0;
bool dragging=false;

void mouse_button(GLFWwindow*w,int b,int a,int m){if(b==GLFW_MOUSE_BUTTON_LEFT)dragging=(a==GLFW_PRESS);}
void cursor_pos(GLFWwindow*w,double x,double y){if(dragging){camYaw+=(x-lastX)*0.005f;camPitch+=(y-lastY)*0.005f;}lastX=x;lastY=y;}
void scroll(GLFWwindow*w,double x,double y){camZoom-=y*0.3f;if(camZoom<2.0f)camZoom=2.0f;if(camZoom>20.0f)camZoom=20.0f;}

const char* vsrc=R"(
#version 410 core
layout(location=0)in vec3 pos;
uniform mat4 mvp;
out vec3 vPos;
void main(){vPos=pos;gl_Position=mvp*vec4(pos,1.0);}
)";

const char* fGrid=R"(
#version 410 core
out vec4 FragColor;
uniform vec3 base;
void main(){FragColor=vec4(base,1.0);}
)";

const char* fSphere=R"(
#version 410 core
in vec3 vPos;
out vec4 FragColor;
void main(){
    float intensity=dot(normalize(vec3(0,1,1)),normalize(vPos));
    intensity=clamp(intensity,0.0,1.0);
    vec3 color=mix(vec3(0.0),vec3(0.1,0.1,0.15),intensity);
    FragColor=vec4(color,1.0);
}
)";
const char* fDisk = R"(
#version 410 core
in vec3 vPos;
out vec4 FragColor;
uniform float time;

void main(){
    float r = length(vPos.xz);
    float angle = atan(vPos.z, vPos.x);

    // rotating plasma waves (flowing look)
    float swirl = sin(angle * 8.0 + time * 3.0) * 0.1;
    r += swirl * 0.1;

    // smooth emission falloff, no black outer fade
    float inner = 0.7;
    float outer = 1.8;
    float band = smoothstep(inner, inner + 0.05, r) * (1.0 - smoothstep(outer - 0.15, outer, r));
    float emission = pow(band, 1.5);

    // slight bend above horizon to fake gravity warp
    float bend = exp(-pow(r - 1.0, 2.0) * 6.0) * 0.5;

    // color glow (hot inner, cooler outer)
    vec3 hot = vec3(1.4, 0.8, 0.3);
    vec3 cool = vec3(0.7, 0.3, 0.1);
    vec3 col = mix(cool, hot, band);
    col *= 1.0 + bend * 0.5;

    // mild doppler shift
    float doppler = 0.5 + 0.5 * sin(angle + time);
    col *= vec3(1.0 - doppler * 0.15, 1.0 - doppler * 0.3, 1.0);

    FragColor = vec4(col * emission, 1.0);
}
)";

GLuint makeShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    return shader;
}

GLuint makeProg(const char* vertexSrc, const char* fragSrc) {
    GLuint program = glCreateProgram();
    GLuint vs = makeShader(GL_VERTEX_SHADER, vertexSrc);
    GLuint fs = makeShader(GL_FRAGMENT_SHADER, fragSrc);

    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);

    glDeleteShader(vs);
    glDeleteShader(fs);

    return program;
}

void makeSphere(int stacks,int slices,std::vector<float>&v,std::vector<unsigned int>&ind){
    for(int i=0;i<=stacks;i++){
        float phi=M_PI*i/stacks;
        for(int j=0;j<=slices;j++){
            float theta=2*M_PI*j/slices;
            float x=sin(phi)*cos(theta);
            float y=cos(phi);
            float z=sin(phi)*sin(theta);
            v.push_back(x*0.5f);
            v.push_back(y*0.5f);
            v.push_back(z*0.5f);
        }
    }
    for(int i=0;i<stacks;i++){
        for(int j=0;j<slices;j++){
            int first=i*(slices+1)+j;
            int second=first+slices+1;
            ind.push_back(first);
            ind.push_back(second);
            ind.push_back(first+1);
            ind.push_back(second);
            ind.push_back(second+1);
            ind.push_back(first+1);
        }
    }
}

void makeDisk(float inner,float outer,int segs,std::vector<float>&v,std::vector<unsigned int>&ind){
    for(int i=0;i<=segs;i++){
        float a=2*M_PI*i/segs;
        float x=cos(a),z=sin(a);
        v.push_back(inner*x);v.push_back(0);v.push_back(inner*z);
        v.push_back(outer*x);v.push_back(0);v.push_back(outer*z);
    }
    for(int i=0;i<segs;i++){
        int i0=i*2,i1=i*2+1,i2=i*2+2,i3=i*2+3;
        ind.push_back(i0);ind.push_back(i1);ind.push_back(i2);
        ind.push_back(i1);ind.push_back(i3);ind.push_back(i2);
    }
}

int main(){
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,1);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow*w=glfwCreateWindow(width,height,"black hole IT-2307",NULL,NULL);
    glfwMakeContextCurrent(w);
    gladLoadGLLoader((GLADloadproc)glfwGetProcAddress);
    glEnable(GL_DEPTH_TEST);
    glfwSetMouseButtonCallback(w,mouse_button);
    glfwSetCursorPosCallback(w,cursor_pos);
    glfwSetScrollCallback(w,scroll);

    GLuint gridProg=makeProg(vsrc,fGrid);
    GLuint sphereProg=makeProg(vsrc,fSphere);
    GLuint diskProg=makeProg(vsrc,fDisk);

    // grid mesh
    std::vector<float> grid;
    int N=60;
    for(int i=-N;i<=N;i++){
        for(int j=-N;j<=N;j++){
            float x=i*0.1f,z=j*0.1f;
            float r=sqrt(x*x+z*z);
            float y=-exp(-r*r)*1.5f;
            grid.push_back(x);grid.push_back(y);grid.push_back(z);
        }
    }
    std::vector<unsigned int> lines;
    for(int i=0;i<2*N+1;i++)for(int j=0;j<2*N;j++){lines.push_back(i*(2*N+1)+j);lines.push_back(i*(2*N+1)+j+1);}
    for(int j=0;j<2*N+1;j++)for(int i=0;i<2*N;i++){lines.push_back(i*(2*N+1)+j);lines.push_back((i+1)*(2*N+1)+j);}
    GLuint vaoGrid,vboGrid,eboGrid;
    glGenVertexArrays(1,&vaoGrid);
    glGenBuffers(1,&vboGrid);
    glGenBuffers(1,&eboGrid);
    glBindVertexArray(vaoGrid);
    glBindBuffer(GL_ARRAY_BUFFER,vboGrid);
    glBufferData(GL_ARRAY_BUFFER,grid.size()*sizeof(float),grid.data(),GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,eboGrid);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,lines.size()*sizeof(unsigned int),lines.data(),GL_STATIC_DRAW);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,3*sizeof(float),(void*)0);
    glEnableVertexAttribArray(0);

    // sphere mesh
    std::vector<float> sphereV;std::vector<unsigned int> sphereI;
    makeSphere(64,64,sphereV,sphereI);
    GLuint vaoSphere,vboSphere,eboSphere;
    glGenVertexArrays(1,&vaoSphere);
    glGenBuffers(1,&vboSphere);
    glGenBuffers(1,&eboSphere);
    glBindVertexArray(vaoSphere);
    glBindBuffer(GL_ARRAY_BUFFER,vboSphere);
    glBufferData(GL_ARRAY_BUFFER,sphereV.size()*sizeof(float),sphereV.data(),GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,eboSphere);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,sphereI.size()*sizeof(unsigned int),sphereI.data(),GL_STATIC_DRAW);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,3*sizeof(float),(void*)0);
    glEnableVertexAttribArray(0);

    // disk mesh (real ring)
    std::vector<float> diskV;std::vector<unsigned int> diskI;
    makeDisk(0.7f,1.4f,720,diskV,diskI);
    GLuint vaoDisk,vboDisk,eboDisk;
    glGenVertexArrays(1,&vaoDisk);
    glGenBuffers(1,&vboDisk);
    glGenBuffers(1,&eboDisk);
    glBindVertexArray(vaoDisk);
    glBindBuffer(GL_ARRAY_BUFFER,vboDisk);
    glBufferData(GL_ARRAY_BUFFER,diskV.size()*sizeof(float),diskV.data(),GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,eboDisk);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,diskI.size()*sizeof(unsigned int),diskI.data(),GL_STATIC_DRAW);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,3*sizeof(float),(void*)0);
    glEnableVertexAttribArray(0);

    float t=0;
    while(!glfwWindowShouldClose(w)){
        glClearColor(0,0,0,1);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        t+=0.01f;

        vec3 camPos=vec3(camZoom*sin(camPitch)*cos(camYaw),camZoom*cos(camPitch),camZoom*sin(camPitch)*sin(camYaw));
        mat4 view=lookAt(camPos,vec3(0,0,0),vec3(0,1,0));
        mat4 proj=perspective(radians(45.0f),(float)width/height,0.1f,100.0f);
        mat4 vp=proj*view;

        // grid
        glUseProgram(gridProg);
        glUniformMatrix4fv(glGetUniformLocation(gridProg,"mvp"),1,GL_FALSE,value_ptr(vp));
        glUniform3f(glGetUniformLocation(gridProg,"base"),1.0f,0.4f,0.0f);
        glBindVertexArray(vaoGrid);
        glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
        glDrawElements(GL_LINES,lines.size(),GL_UNSIGNED_INT,0);

        // sphere (black hole body)
        glUseProgram(sphereProg);
        mat4 modelS=scale(mat4(1.0f),vec3(0.7f));
        mat4 mvpS=vp*modelS;
        glUniformMatrix4fv(glGetUniformLocation(sphereProg,"mvp"),1,GL_FALSE,value_ptr(mvpS));
        glBindVertexArray(vaoSphere);
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
        glDrawElements(GL_TRIANGLES,sphereI.size(),GL_UNSIGNED_INT,0);

        // disk (horizontal)
        glUseProgram(diskProg);
        mat4 modelD=rotate(mat4(1.0f),radians(0.0f),vec3(1,0,0));
        modelD=rotate(modelD,t*0.2f,vec3(0,1,0));                 // slow spin
        mat4 mvpD=vp*modelD;
        glUniformMatrix4fv(glGetUniformLocation(diskProg,"mvp"),1,GL_FALSE,value_ptr(mvpD));
        glUniform1f(glGetUniformLocation(diskProg,"time"),t);
        glBindVertexArray(vaoDisk);
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
        glDrawElements(GL_TRIANGLES,diskI.size(),GL_UNSIGNED_INT,0);

        glfwSwapBuffers(w);
        glfwPollEvents();
    }
    glfwTerminate();
}
