#ifndef TZW_MODELLOADER_H
#define TZW_MODELLOADER_H
#include "../../Engine/EngineDef.h"
#include <rapidjson/rapidjson.h>
#include <rapidjson/document.h>
#include <unordered_map>
#include <mutex>
#include <memory>
#include "Technique/Material.h"
#include <vector>
#include <string>

namespace tzw {
class Model;
class Mesh;
class ModelLoader : public Singleton<ModelLoader>
{
public:
    ModelLoader();
    void loadModel(Model * model,std::string filePath, bool useCache = false);

  private:
	struct CachedModel
    {
        std::vector<Mesh*> meshes;
        std::string slots;
    };
    struct ModelMaterialSlots
    {
        std::vector<MaterialBinding*> bindings;
        std::vector<std::unique_ptr<Material>> inlineMaterials;
    };
    std::mutex m_cacheMutex;
    std::unordered_map<std::string, CachedModel> m_modelCache;
    std::unordered_map<std::string, ModelMaterialSlots> m_slotTables;
};

} // namespace tzw

#endif // TZW_MODELLOADER_H
