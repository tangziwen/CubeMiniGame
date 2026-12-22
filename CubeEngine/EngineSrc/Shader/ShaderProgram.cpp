#include "ShaderProgram.h"
#include <string.h>
#define GLEW_STATIC
#include <GL/glew.h>
#include <stdio.h>
#include "Utility/log/Log.h"
#include "BackEnd/RenderBackEnd.h"
#include "Utility/file/Data.h"
#include "Utility/file/Tfile.h"
#include "ShaderMgr.h"
#include "Engine/Engine.h"

using namespace std;
namespace tzw {

ShaderProgram::ShaderProgram(uint32_t mutationFlag, const ShaderSource& vs, const ShaderSource& fs,
        const ShaderSource& tcs, const ShaderSource& tes)
    : m_fragmentShader(fs), m_vertexShader(vs), m_tessellationControlShader(tcs),
      m_tessellationEvaluationShader(tes), m_mutationFlag(mutationFlag), shader(nullptr)
{
    createShader(true);
}

void ShaderProgram::use()
{
    glUseProgram(shader->m_uid);

}

int ShaderProgram::getShaderId()
{
    return this->shader->m_uid;
}

void ShaderProgram::setUniformInteger(const char *str, int value)
{
        int ptr =uniformLocation(str);
        if(ptr!=-1)
        {
            glUniform1i(ptr,value);
			RenderBackEnd::shared()->selfCheck();
        }
        else{
            //T_LOG<<"there is no uniform called:"<<str<<"in shader :"<<this->shader;
        }
}

void ShaderProgram::setUniformMat4v(const char *str, const float *array, bool transpose, int count)
{
        int ptr =uniformLocation(str);
        if(ptr!=-1)
        {
            glUniformMatrix4fv(ptr,count,transpose,array);
			RenderBackEnd::shared()->selfCheck();
        }
        else{
            //T_LOG<<"there is no uniform called:"<<str<<"in shader :"<<this->shader;
        }
}

	void ShaderProgram::setUniform3Floatv(const char* str, const vec3* array, int count)
	{
        int ptr =uniformLocation(str);
        if(ptr!=-1)
        {
			glUniform3fv(ptr, count, (const GLfloat*)&array[0]);  
			RenderBackEnd::shared()->selfCheck();
        }
        else{
            //T_LOG<<"there is no uniform called:"<<str<<"in shader :"<<this->shader;
        }
		
	}

	void ShaderProgram::setUniformFloat(const char *str, float value)
{
        int ptr =uniformLocation(str);
        if(ptr!=-1)
        {
            glUniform1f(ptr,value);
			RenderBackEnd::shared()->selfCheck();
        }
        else{
            //T_LOG<<"there is no uniform called:"<<str<<"in shader :"<<this->shader;
        }
}

void ShaderProgram::setUniform3Float(const char *str, float x, float y, float z)
{
        int ptr =uniformLocation(str);
        if(ptr!=-1)
        {
            glUniform3f(ptr,x,y,z);
			RenderBackEnd::shared()->selfCheck();
        }
        else{
            //printf("there is no uniform called:%s in shader : %d",str,this->shader);
        }
}

void ShaderProgram::setUniform3Float(const char *str, vec3 v)
{
    setUniform3Float(str,v.x,v.y,v.z);
}

void ShaderProgram::setUniform2Float(const char *str, float x, float y)
{
        int ptr =uniformLocation(str);
        if(ptr!=-1)
        {
            glUniform2f(ptr,x,y);
			RenderBackEnd::shared()->selfCheck();
        }
        else{
            //T_LOG<<"there is no uniform called:"<<str<<"in shader :"<<this->shader;
        }
}

void ShaderProgram::setUniform2Float(const char * str, vec2 vec)
{
	setUniform2Float(str, vec.x, vec.y);
}

void ShaderProgram::setUniform4Float(const char *str, float x, float y, float z, float w)
{
        int ptr =uniformLocation(str);
        if(ptr!=-1)
        {
            glUniform4f(ptr,x,y,z,w);
			RenderBackEnd::shared()->selfCheck();
        }
        else{
            //T_LOG<<"there is no uniform called:"<<str<<"in shader :"<<this->shader;
        }
}

void ShaderProgram::setUniform4Float(const char *str, vec4 v)
{
    setUniform4Float(str,v.x,v.y,v.z,v.w);
}

unsigned int ShaderProgram::attributeLocation(string name)
{
    auto result = m_locationMap.find(name);
    if(result!=m_locationMap.end())
    {
        return result->second;
    }else
    {
        auto location = glGetAttribLocation(shader->m_uid,name.c_str());
		RenderBackEnd::shared()->selfCheck();
        m_locationMap.insert(std::make_pair(name,location));
        return location;
    }
}

void ShaderProgram::enableAttributeArray(unsigned int attributeId)
{
    glEnableVertexAttribArray(attributeId);
	RenderBackEnd::shared()->selfCheck();
}

void ShaderProgram::setAttributeBuffer(int ID, int dataType, int offset, int size, int stride)
{
    glVertexAttribPointer(ID,size,dataType,GL_FALSE,stride,reinterpret_cast<void *>(offset));
	RenderBackEnd::shared()->selfCheck();
}

void ShaderProgram::setAttributeBufferInt(int ID, int dataType, int offset, int size, int stride)
{
    glVertexAttribIPointer(ID,size,dataType,stride,reinterpret_cast<void *>(offset));
	RenderBackEnd::shared()->selfCheck();
}

int ShaderProgram::uniformLocation(std::string name)
{
	auto iter = m_uniformMap.find(name);
	if(iter != m_uniformMap.end())
	{
		return iter->second;
	}else
	{
		int ptr =glGetUniformLocation(this->shader->m_uid,name.c_str());
		RenderBackEnd::shared()->selfCheck();
		m_uniformMap[name] = ptr;
		return ptr;
	}
}

void ShaderProgram::reload()
{
    Engine::shared()->getRenderBackEnd()->waitForFrameResources();
	m_uniformMap.clear();
	m_locationMap.clear();
	createShader(false);
}

DeviceShaderCollection* ShaderProgram::getDeviceShader()
{
    return shader.get();
}

static ShaderDefines shaderDefines(uint32_t mutationFlag)
{
    ShaderDefines defines;
    for (const auto& macro : ShaderMgr::shared()->m_macros)
        defines.push_back(macro.first + "=" + macro.second);
    if (mutationFlag & static_cast<uint32_t>(ShaderOption::EnableInstanced))
        defines.emplace_back("FLAG_EnableInstanced=1");
    if (mutationFlag & static_cast<uint32_t>(ShaderOption::EnableDoubleSide))
        defines.emplace_back("FLAG_EnableDoubleSide=1");
    return defines;
}

void ShaderProgram::createShader(bool isStrict)
{
    auto shaderObj = Engine::shared()->getRenderBackEnd()->createShader_imp();
    shader.reset(shaderObj, g_RetireDeviceResource);
    if (!shaderObj->create()) {
        fprintf(stderr, "Error creating shader program\n");
        abort();
    }
    // Read a shared source once per program build, including on reload.
    std::unordered_map<std::string, Data> sources;
    const ShaderDefines defines = shaderDefines(m_mutationFlag);
    const auto addStage = [&](const ShaderSource& source, DeviceShaderType type)
    {
        auto it = sources.find(source.path);
        if (it == sources.end())
            it = sources.emplace(source.path, Tfile::shared()->getData(source.path, false)).first;
        const Data& data = it->second;
        shaderObj->addShader(data.getBytes(), data.getSize(), type, source, defines);
    };
    addStage(m_vertexShader, DeviceShaderType::VertexShader);
    addStage(m_fragmentShader, DeviceShaderType::FragmentShader);
    if (!m_tessellationControlShader.path.empty())
        addStage(m_tessellationControlShader, DeviceShaderType::TessControlShader);
    if (!m_tessellationEvaluationShader.path.empty())
        addStage(m_tessellationEvaluationShader, DeviceShaderType::TessEvaulateShader);

    if(!shaderObj->finish()){
        fprintf(stdout, "Create Shader Failed: \n");
        if(isStrict){
            abort();
        }
    }
}

} // namespace tzw

