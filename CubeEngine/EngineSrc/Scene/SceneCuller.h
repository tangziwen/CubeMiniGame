#pragma once
#include "Engine/EngineDef.h"
namespace tzw {
    struct DrawableFrame;
    class Scene;
	class RenderView;
	class SceneCuller:public Singleton<SceneCuller>
	{
	public:
		SceneCuller();
        void syncProxies(Scene* scene, DrawableFrame& frame);
		void collect(RenderView * view);
	};

} // namespace tzw
