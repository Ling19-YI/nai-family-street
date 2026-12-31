// 街区建模（scene 模块，胡智杰）。共用 scene.cpp 的网格生成器，所有尺寸以米为单位。
void oval(Mesh& m, V3 p, V3 r, int slices=16, int bands=10) {
    const auto first=m.positions.size();
    addSphere(m,{},1,slices,bands);
    for(size_t i=first;i<m.positions.size();++i){
        auto& q=m.positions[i];
        m.normals[i]=norm3({q.x/r.x,q.y/r.y,q.z/r.z});
        q={p.x+r.x*q.x,p.y+r.y*q.y,p.z+r.z*q.z};
    }
}

// 奶蛋原网格只有蛋身。以掌心为关节，所有部件在同一局部坐标系装配。
void umbrella(Mesh& egg, Mesh& hand, Mesh& trim) {
    const V3 palm{.81f,.86f,.36f}, hub{.39f,2.32f,.29f};
    const V3 axis=norm3(sub3(hub,palm));
    const V3 u=norm3(cross3(axis,{0,0,1})), v=cross3(u,axis);
    auto rod=[&](float d){return add3(palm,mul3(axis,d));};
    const auto first=egg.positions.size();
    const auto start=egg.uvs.size();
    addCylinder(egg,rod(-.27f),rod(length3(sub3(hub,palm))+.086f),.021f,16);
    addSphere(egg,add3(hub,mul3(axis,.08f)),.039f,12,8);
    // J 形弯柄与伞杆共端点。
    V3 prev=rod(-.27f);
    for(int i=1;i<=16;i++){
        float a=i*kPi/16;
        V3 q=add3(rod(-.27f-.093f*std::sin(a)),mul3(u,.093f*(1-std::cos(a))));
        addCylinder(egg,prev,q,.032f,10);
        addSphere(egg,q,.032f,8,5);
        prev=q;
    }
    // 外沿随伞骨起伏，内外两层使用相反法线。伞骨从中心毂延伸到包边。
    auto cloth=[&](int i,float t){
        float a=i*kPi/40, wave=std::sin(4*a);
        V3 radial=add3(mul3(u,std::cos(a)),mul3(v,std::sin(a)));
        return add3(add3(hub,mul3(radial,t*(1.01f-.055f*wave*wave*t))),
                    mul3(axis,-t*t*(.40f-.045f*wave*wave)));
    };
    for(int i=0;i<80;i++){
        for(int j=0;j<10;j++){
            float t=j*.1f;
            V3 p[]={cloth(i,t),cloth(i+1,t),cloth(i+1,t+.1f),cloth(i,t+.1f)};
            V2 uv[4]{};
            V3 n[4];
            for(int k=0;k<4;k++) n[k]=norm3(add3(axis,mul3(sub3(p[k],hub),.68f)));
            for(int side=0;side<2;side++){
                if(j) addQuadAuto(egg,p,uv,n);
                else {
                    V3 top[]={p[0],p[2],p[3]}, ns[]={n[0],n[2],n[3]};
                    addTriAuto(egg,top,uv,ns);
                }
                for(auto& normal:n) normal=mul3(normal,-1);
            }
            if(i%10==0) addCylinder(trim,p[0],p[3],.009f,6);
        }
        addCylinder(trim,cloth(i,1),cloth(i+1,1),.013f,6);
        if(i%10==0) addSphere(trim,cloth(i,1),.024f,8,5);
    }
    for(size_t i=start;i<egg.uvs.size();i++) egg.uvs[i]={472.5f/512,65.5f/341};
    addCylinder(trim,rod(-.18f),rod(.16f),.035f,12);
    const V3 elbow{.73f,.72f,.30f};
    addCylinder(hand,{.54f,.80f,.24f},elbow,.092f,16);
    addSphere(hand,elbow,.094f,16,10);
    addCylinder(hand,elbow,palm,.092f,16);
    oval(hand,palm,{.13f,.118f,.112f});
    oval(hand,{.75f,.91f,.433f},{.072f,.068f,.065f});
    oval(hand,{.84f,.825f,.445f},{.084f,.046f,.041f});
    const auto origin=exhibits[1].center;
    for(size_t i=first;i<egg.positions.size();i++) egg.positions[i]=add3(egg.positions[i],origin);
    translateMesh(hand,origin);
    translateMesh(trim,origin);
}

void lampDetails(Mesh& white, Mesh& dark, V3 light){
    auto bulb=add3(light,{.30f,.04f,0});
    addSphere(white,bulb,.146f,14,8);
    addCylinder(dark,add3(bulb,{0,.115f,0}),add3(bulb,{0,.19f,0}),.195f,16);
}

void streetBlock(Scene& sc,const std::filesystem::path& assets,V3 light,
                 bool reduced, std::array<size_t,2>& lampStarts){
    // 生成过程中分色建模。出场景前合并为原来的六组街景，避免扩大外部材质表。
    std::array<Mesh,25> pieces;
    auto part=[&](int id,const char* name,RGB rgb)->Mesh&{
        Mesh& m=pieces.at(id-10);
        m.name=name; m.material=makeMaterial(rgb,{.045f,.045f,.045f},36);
        return m;
    };
    auto& west=part(10,"west-shops",{.93f,.78f,.55f});
    auto& east=part(11,"east-shops",{.62f,.78f,.78f});
    auto& hall=part(12,"north-house",{.96f,.90f,.72f});
    auto& roof=part(13,"alley-roofs",{.16f,.23f,.29f});
    auto& wood=part(14,"shop-wood",{.44f,.23f,.12f});
    auto& red=part(15,"street-accents",{.93f,.22f,.105f});
    auto& asphalt=part(16,"avenue",{.22f,.264f,.31f});
    auto& white=part(17,"ivory",{1,.97f,.85f});
    auto& yellow=part(18,"safety-yellow",{1,.66f,.08f});
    auto& teal=part(19,"bus-shelter",{.035f,.39f,.38f});
    auto& dark=part(20,"iron",{.054f,.104f,.136f});
    auto& glass=part(21,"glazing",{.13f,.335f,.435f});
    auto& walk=part(22,"sidewalk",{.72f,.705f,.64f});
    auto& leaf=part(23,"shade-trees",{.105f,.40f,.18f});
    auto& lime=part(24,"new-leaves",{.42f,.69f,.18f});
    auto& green=part(25,"foliage",{.21f,.545f,.19f});
    auto& bus=part(26,"city-bus",{.035f,.52f,.47f});
    auto& rubber=part(27,"tyres",{.03f,.045f,.06f});
    auto& signs=part(28,"wayfinding",{1,1,1});
    auto& hand=part(29,"egg-grip",{1,.79f,.395f});
    auto& brass=part(30,"umbrella-ribs",{.82f,.45f,.105f});
    auto& mint=part(31,"mint",{.52f,.86f,.78f});
    auto& salmon=part(32,"coral",{1,.51f,.34f});
    auto& sky=part(33,"skyline",{.58f,.72f,.78f});
    auto& silver=part(34,"silver",{.54f,.61f,.65f});
    umbrella(sc.meshes[1],hand,brass);
    // 仅减少街景圆周和纬线采样，人物、握伞配件和灯具不经过这里。
    auto segments=[reduced](int n){return reduced ? std::max(5,(2*n+1)/3) : n;};
    auto bands=[reduced](int n){return reduced ? std::max(3,(2*n+1)/3) : n;};
    auto streetCylinder=[&](Mesh& m,V3 a,V3 b,float r,int n){
        addCylinder(m,a,b,r,segments(n));
    };
    auto streetOval=[&](Mesh& m,V3 p,V3 r,int n=16,int k=10){
        oval(m,p,r,segments(n),bands(k));
    };
    auto atlas=std::make_shared<Texture>();
    if(!loadPPM(assets/"textures"/"signs.ppm",*atlas) || atlas->width<25 || atlas->height<12){
        std::fprintf(stderr,"street: signs.ppm unavailable, using plain panels.\n");
        *atlas=Texture{32,12,std::vector<RGB>(32*12,RGB{.92f,.81f,.53f})};
    }
    // 在展签图集下边追加一行色样。标牌继续使用连续 UV，其他构件采样固定色块。
    const int rows=atlas->height++;
    atlas->pixels.resize(atlas->width*atlas->height);
    const float signScale=float(rows)/atlas->height;
    auto label=[&](int row,float x,float y,float z,float w,float h){
        float t=(row+.005f)/12*signScale,b=(row+.995f)/12*signScale;
        V3 p[]={{x-w/2,y+h/2,z},{x+w/2,y+h/2,z},{x+w/2,y-h/2,z},{x-w/2,y-h/2,z}};
        V2 uv[]={{.001f,t},{.999f,t},{.999f,b},{.001f,b}};
        V3 n[]={{0,0,1},{0,0,1},{0,0,1},{0,0,1}};
        addQuadAuto(signs,p,uv,n);
    };
    auto box=[](Mesh& m,float x,float y,float z,float w,float h,float d){
        addBox(m,{x,y,z},{w/2,h/2,d/2});
    };
    // 南岸路。路床低于缘石，斑马线和双黄线避让行人通道。
    box(asphalt,0,-.23f,12.65f,64,.20f,7.5f);
    box(walk,0,-.16f,18.9f,64,.32f,5);
    box(walk,0,-.165f,-3.6f,64,.32f,25);
    for(int i=-23;i<=23;i++){
        float x=i*1.3f;
        for(float z:{8.81f,16.5f}) box(white,x,-.065f,z,1.284f,.14f,.20f);
        if(std::abs(i)>1)box(yellow,x,.005f,8.35f,1.29f,.019f,.23f);
    }
    for(int i=0;i<10;i++)box(white,0,-.126f,9.5f+.70f*i,2.85f,.009f,.38f);
    for(float sign:{-1.f,1.f}){
        for(float z:{12.56f,12.74f})box(yellow,sign*16,-.125f,z,28,.012f,.071f);
        for(float z:{9.22f,16.08f})box(white,sign*16,-.126f,z,28,.009f,.10f);
        box(white,sign*2.05f,-.125f,12.65f-sign*1.74f,.25f,.011f,3.08f);
    }
    for(int i=0;i<8;i++)box(yellow,3+i*1.12f,-.122f,11.93f,.74f,.014f,.11f);

    for(float x:{-4.3f,9.66f}){
        box(dark,x,-.119f,9.5f,.87f,.016f,.43f);
        for(int i=0;i<9;i++)box(silver,x-.36f+.09f*i,-.107f,9.5f,.035f,.012f,.41f);
    }
    // 候车亭，双层挑檐、背板、换乘线路图、木条椅与独立站柱。
    for(float x:{2.35f,5.94f,7.45f}){
        box(dark,x,1.35f,6.42f,.105f,2.7f,.12f);
        box(teal,x,2.62f,7.05f,.11f,.11f,1.9f);
        streetCylinder(dark,{x,2.05f,6.42f},{x,2.65f,7.52f},.043f,10);
    }
    for(float x:{2.72f,4.92f,7.12f})box(white,x,2.66f,7.22f,1.82f,.064f,.13f);
    box(teal,4.9f,2.78f,7.02f,5.73f,.19f,2.03f);
    box(white,4.9f,2.91f,7.02f,5.8f,.085f,2.1f);
    box(yellow,4.9f,2.708f,8.047f,5.73f,.05f,.045f);
    box(teal,4.9f,2.53f,7.935f,5.73f,.32f,.1f);
    label(1,4.9f,2.615f,8.08f,4.32f,.47f);
    box(glass,4.14f,1.33f,6.423f,3.48f,1.88f,.043f);
    for(float x:{3.5f,4.73f})box(silver,x,1.33f,6.46f,.04f,1.9f,.045f);
    box(mint,4.14f,1.4f,6.46f,3.48f,.116f,.03f);
    box(teal,6.7f,1.37f,6.46f,1.46f,2.06f,.14f);
    box(white,6.7f,1.37f,6.55f,1.30f,1.89f,.044f);
    label(8,6.7f,2.12f,6.59f,1.28f,.31f);
    label(9,6.7f,.66f,6.59f,1.23f,.25f);
    for(int j=0;j<3;j++){
        float y=1.14f+j*.28f;
        Mesh& line=j==0?red:j==1?teal:yellow;
        box(line,6.7f,y,6.59f,1.1f,.039f,.023f);
        for(int i=0;i<5;i++) addSphere(line,{6.21f+i*.245f,y,6.61f},.052f,8,5);
    }
    for(float x:{2.91f,5.25f})box(dark,x,.24f,6.96f,.12f,.48f,.49f);
    for(int i=0;i<4;i++){
        box(wood,4.08f,.48f,6.75f+.141f*i,3.08f,.085f,.127f);
        box(wood,4.08f,.69f+.119f*i,6.68f,3.08f,.101f,.074f);
    }
    streetCylinder(dark,{1.86f,0,8},{1.86f,2.12f,8},.044f,12);
    streetCylinder(teal,{1.86f,2.15f,7.94f},{1.86f,2.15f,8.05f},.37f,36);
    box(white,1.86f,2.16f,8.06f,.43f,.35f,.035f);
    box(glass,1.86f,2.21f,8.085f,.355f,.152f,.024f);
    for(float x:{1.725f,1.995f})addSphere(dark,{x,1.98f,8.088f},.053f,10,6);

    for(float x:{1.725f,1.995f}) addSphere(yellow,{x,2.045f,8.088f},.031f,8,5);
    // 18 路低地板巴士。车头朝 +X，前窗、侧窗与轮毂分层。
    box(bus,-6.93f,.90f,10.72f,8.52f,1.21f,2.39f);
    box(white,-6.93f,2.15f,10.72f,8.48f,1.63f,2.36f);
    box(teal,-6.93f,2.99f,10.72f,8.48f,.13f,2.36f);
    box(silver,-7.1f,3.12f,10.72f,4.5f,.19f,1.44f);
    box(yellow,-6.93f,1.21f,10.72f,8.545f,.095f,2.422f);
    for(float side:{-1.f,1.f}){
        float z=10.72f+side*1.20f;
        box(dark,-6.93f,2.1f,z,8.43f,1.29f,.05f);
        for(int i=0;i<7;i++){
            float x=-10.5f+i*1.19f;
            box(glass,x,2.08f,z+.04f*side,1.112f,1.11f,.044f);
            box(dark,x,2.37f,z+.07f*side,1.112f,.045f,.026f);
        }
        for(float x:{-9.59f,-4.33f}){
            auto wheel=[&](Mesh& m,float r,float depth){
                streetCylinder(m,{x,.413f,z-.19f*side},{x,.413f,z+side*depth},r,28);
            };
            wheel(rubber,.544f,.093f);wheel(silver,.327f,.114f);wheel(dark,.158f,.13f);
            for(int k=0;k<6;k++) addSphere(white,{x+.23f*std::cos(k*kPi/3),.413f+.23f*std::sin(k*kPi/3),z+side*.137f},.034f,6,4);
        }
        box(dark,-2.77f,2.60f,z,.58f,.044f,.12f);
        box(dark,-2.52f,2.36f,z,.12f,.46f,.18f);
    }
    // 最前侧窗与外摆车门分缝
    for(float x:{-3.73f,-3.26f,-2.79f})box(rubber,x,1.45f,12.008f,.036f,2.01f,.027f);
    for(float x:{-3.49f,-3.03f}){
        box(dark,x,1.18f,11.985f,.442f,1.47f,.031f);
        box(glass,x,1.31f,12.007f,.34f,1.07f,.025f);
        box(yellow,x,.53f,12.013f,.41f,.045f,.017f);
    }
    box(dark,-2.68f,2.07f,10.72f,.074f,1.67f,2.30f);
    box(glass,-2.624f,1.95f,10.72f,.046f,1.25f,2.15f);
    box(dark,-2.59f,1.91f,10.72f,.035f,1.27f,.061f);
    for(float z:{9.89f,11.55f})box(white,-2.64f,.82f,z,.11f,.18f,.49f);
    box(yellow,-2.63f,.54f,10.72f,.14f,.19f,.58f);
    box(dark,-2.64f,.32f,10.72f,.16f,.13f,2.38f);
    label(10,-6.96f,.88f,11.94f,3.44f,.48f);
    label(2,-4.39f,2.54f,12.036f,2.95f,.34f);


    // 街边店铺，深窗套、凸檐、条纹布篷和屋顶女儿墙。
    auto facade=[&](Mesh& wall,float x,float z,float w,int floors,int banner){
        const float h=3.25f+2.32f*floors;
        box(wall,x,h/2,z-2.5f,w,h,5);
        box(roof,x,h,z-2.5f,w+.24f,.19f,5.32f);
        box(white,x,h-.28f,z,w+.14f,.104f,.26f);
        int count=int(w/1.65f);
        for(int j=0;j<count;j++){
            float span=w/count, xc=x-w/2+span*(j+.5f);
            for(int k=0;k<=floors;k++){
                float y=k==0?1.25f:2.08f+k*2.32f;
                float size=k==0?2.34f:1.39f;
                box(white,xc,y,z+.037f,span*.81f,size+.13f,.1f);
                box(glass,xc,y,z+.091f,span*.73f,size,.034f);
                box(roof,xc,y,z+.124f,.05f,size,.043f);
                box(roof,xc,y+.26f*size,z+.124f,span*.73f,.048f,.043f);
                box(white,xc,y-size/2,z+.15f,span*.88f,.108f,.33f);
            }
        }
        if(banner>=0){
            box(wood,x,2.99f,z+.145f,w*.87f,.66f,.24f);
            label(banner,x,2.99f,z+.28f,w*.82f,.59f);
            for(int k=0;k<18;k++){
                Mesh& fabric=k%2==0?white:banner==6?red:teal;
                box(fabric,x-w/2+w*(k+.5f)/18,2.56f,z+.435f,w/18,.15f,.96f);
            }
        }
    };
    facade(west,-5.43f,5.1f,6.84f,1,6);
    facade(east,7.64f,2.68f,5.86f,2,7);
    facade(salmon,13.78f,3.18f,6.39f,1,6);
    facade(mint,-12.25f,4.73f,6.79f,2,7);
    for(int i=-3;i<=3;i++)
        facade(i%2?sky:walk,7.1f*i,-11.3f,7.05f,2+(i+3)%3,-1);
    // 西侧保留实验墙所在的店铺，反光面留空，Q 到灯的路径不设置装饰。
    box(west,-3.53f,2.54f,-2.78f,3.05f,5.08f,5.62f);
    box(west,-3.53f,2.54f,1.57f,3.05f,5.08f,3.08f);
    box(roof,-3.56f,5.1f,-1.2f,3.67f,.22f,8.96f);
    for(float z:{-4.52f,-3.12f,-1.72f,-.32f,1.08f,2.48f,3.88f}){
        box(glass,-1.99f,3.96f,z,.056f,1.32f,1.035f);
        box(wood,-1.91f,3.96f,z,.083f,1.32f,.05f);
        box(white,-1.9f,3.25f,z,.26f,.12f,1.16f);
    }
    for(float z:{-2.53f,1.54f,4.95f})box(wood,-1.932f,1.5f,z,.154f,3,.102f);
    box(wood,-1.925f,3,-.42f,.16f,.146f,9.13f);
    box(glass,-1.984f,1.36f,3.26f,.051f,2.24f,2.98f);
    for(float z:{2.03f,3.27f,4.53f})box(wood,-1.93f,1.36f,z,.072f,2.29f,.081f);
    // 东面的书店橱窗与分格遮阳篷
    for(float z:{-1.55f,.02f,1.59f}){
        for(float y:{1.38f,4.14f,6.4f}){
            box(white,4.69f,y,z,.09f,1.98f,1.46f);
            box(glass,4.63f,y,z,.05f,1.84f,1.32f);
            box(roof,4.58f,y,z,.058f,1.85f,.052f);
            box(roof,4.58f,y+.45f,z,.058f,.052f,1.35f);
            box(white,4.57f,y-.98f,z,.35f,.082f,1.48f);
        }
        box(wood,4.47f,.26f,z,.42f,.51f,1.42f);
        for(int i=0;i<6;i++){
            float p=z-.59f+i*.23f;
            streetOval(i%2?leaf:green,{4.42f,.61f,p},{.23f,.23f,.25f},8,5);
            addSphere(i%2?yellow:red,{4.29f,.77f,p},.076f,8,5);
        }
    }
    for(int k=0;k<14;k++)box(k%2?red:white,4.28f,2.79f,-2.12f+.34f*k,1,.185f,.34f);
    for(float z:{-1.65f,.05f,1.75f}){
        streetCylinder(wood,{3.91f,2.37f,z},{3.91f,2.79f,z},.021f,8);
        streetOval(red,{3.91f,2.29f,z},{.158f,.21f,.158f});
        box(yellow,3.91f,2.07f,z,.12f,.042f,.12f);
    }
    // 远端的低墙与绿带封住场景边界。
    box(mint,15.62f,1.08f,-6.62f,.31f,2.16f,9.51f);
    for(int k=0;k<9;k++)streetOval(k%2?leaf:green,{14.88f,.83f,-10.3f+k},{1.f,1.32f,1.07f},9,6);
    box(sky,-22.f,2.61f,12.4f,2.3f,5.22f,17.2f);
    for(int k=0;k<9;k++)streetOval(k%2?green:leaf,{-20.7f,1.2f,5.3f+1.82f*k},{1.1f,2.41f,1.24f},9,6);
    // 街口导向牌，不进入条纹校准区。
    box(teal,1.43f,4.06f,-1.985f,4.04f,.56f,.137f);
    label(11,1.43f,4.06f,-1.9f,3.86f,.548f);
    for(float u:{.24f,.71f}){
        auto p=canopyPoint(u,0);
        streetCylinder(teal,p,{p.x,3.86f,p.z},.037f,10);
    }
    // 01 茶室门前。给小奶娃伸出的手留出空间，茶色木台配黄边。
    auto disc=[&](Mesh& m,V3 c,float y,float top,float r){
        streetCylinder(m,{c.x,y,c.z},{c.x,top,c.z},r,72);
    };
    auto little=exhibits[0].center;
    disc(wood,little,-.033f,.003f,1.18f);
    disc(yellow,little,.003f,.007f,1.11f);
    disc(hall,little,.007f,.010f,1.01f);
    box(wood,-3.45f,2.37f,5.99f,2.58f,.42f,.12f);
    label(3,-3.45f,2.37f,6.06f,2.48f,.37f);
    for(float x:{-4.92f,-2.05f}){
        streetCylinder(wood,{x,2.17f,5.87f},{x,2.56f,5.87f},.018f,8);
        streetOval(red,{x,1.97f,5.87f},{.185f,.264f,.185f});
        box(yellow,x,1.72f,5.87f,.145f,.05f,.145f);
    }

    // 02 只为奶蛋保留一座展台。弧形拱窗和下雨的竖线衬托黑色伞面。
    box(hall,1.53f,2.3f,-6.17f,7.31f,4.6f,1.18f);
    box(teal,1.53f,4.62f,-6.17f,7.61f,.16f,1.54f);
    box(teal,1.53f,4.02f,-5.52f,6.89f,.85f,.18f);
    label(0,1.53f,4.02f,-5.415f,5.12f,.825f);
    const auto egg=exhibits[1].center;
    disc(salmon,egg,-.03f,.005f,1.11f);
    disc(white,egg,.005f,.009f,1.035f);
    box(mint,1.19f,1.38f,-5.547f,3.36f,2.76f,.105f);
    for(int j=0;j<2;j++){
        float r=1.42f-.08f*j;
        streetCylinder(j?hall:salmon,{1.19f,1.33f,-5.487f+j*.035f},{1.19f,1.33f,-5.454f+j*.035f},r,80);
        box(j?hall:salmon,1.19f,.665f,-5.47f+j*.035f,r*2,1.33f,.03f);
    }
    box(salmon,-.88f,2.59f,-5.345f,1.86f,.38f,.17f);
    label(4,-.88f,2.59f,-5.244f,1.82f,.35f);
    for(int i=0;i<10;i++){
        float x=i<5?-1.67f+i*.222f:3.12f+(i-5)*.403f;
        float y=1.84f+.52f*std::sin(i*2.4f);
        streetCylinder(mint,{x,y,-5.53f},{x,3.17f,-5.53f},.012f,6);
        streetOval(i%3?teal:salmon,{x,y,-5.53f},{.069f,.122f,.069f},10,6);
    }

    // 03 东侧小庭院。池畔步石、荷叶与水纹围绕奶蛙，低矮池沿让出脚部视线。
    const auto frog=exhibits[2].center;
    disc(walk,frog,-.10f,.001f,2.53f);
    disc(teal,frog,.002f,.005f,2.38f);
    disc(glass,frog,.005f,.008f,2.22f);
    for(float r:{1.05f,1.43f,1.94f}){
        for(int k=0;k<80;k++){
            if(std::sin(.23f*k+5*r)<-.24f)continue;
            auto ripple=[&](int a){
                return V3{frog.x+r*std::cos(a*kPi/40),.014f,frog.z+r*std::sin(a*kPi/40)};
            };
            streetCylinder(mint,ripple(k),ripple(k+1),.009f,5);
        }
    }
    disc(leaf,frog,.01f,.017f,.92f);
    disc(green,frog,.017f,.022f,.84f);
    for(int k=0;k<14;k++){
        float a=2*k*kPi/14,r=k%2?1.48f:1.92f;
        V3 c={frog.x+r*std::cos(a),.018f,frog.z+r*std::sin(a)};
        disc(k%2?green:lime,c,.012f,.035f,k%2?.29f:.37f);
        if(k%3==0){
            for(int n=0;n<6;n++){
                float b=n*kPi/3;
                streetOval(salmon,add3(c,{.093f*std::cos(b),.08f,.093f*std::sin(b)}),{.068f,.092f,.068f},8,6);
            }
            streetOval(yellow,add3(c,{0,.13f,0}),{.062f,.055f,.062f},8,6);
        }
    }
    for(int k=0;k<19;k++){
        float a=-.22f-k*.15f;
        V3 c{frog.x+2.47f*std::cos(a),.14f,frog.z+2.47f*std::sin(a)};
        streetOval(k%2?walk:silver,c,{.28f,.19f,.25f},11,6);
        streetOval(k%3?leaf:green,add3(c,{0,.27f,-.34f}),{.62f,.61f+.24f*std::sin(k*1.9f),.54f},10,7);
    }
    box(mint,8.45f,1.64f,-9.88f,6.79f,3.29f,.39f);
    box(teal,8.45f,3.34f,-9.88f,6.96f,.14f,.53f);
    for(float x:{7.39f,10.24f})box(wood,x,1.58f,-9.51f,.10f,3.16f,.15f);
    box(teal,8.82f,3.10f,-9.39f,3.22f,.54f,.15f);
    label(5,8.82f,3.10f,-9.291f,3.02f,.485f);
    // 由同一控制网求取波浪边梁、支撑柱和棚顶。
    for(float u:{0.f,1.f})for(float v:{0.f,1.f}){
        V3 q=canopyPoint(u,v);
        streetCylinder(teal,{q.x,0,q.z},q,.061f,14);
        streetCylinder(dark,{q.x,0,q.z},{q.x,.27f,q.z},.093f,14);
    }
    for(int i=0;i<32;i++){
        float a=i/32.f,b=(i+1)/32.f;
        streetCylinder(teal,canopyPoint(a,0),canopyPoint(b,0),.065f,10);
        streetCylinder(white,add3(canopyPoint(a,0),{0,.056f,0}),add3(canopyPoint(b,0),{0,.056f,0}),.039f,10);
        for(float u:{0.f,1.f})streetCylinder(teal,canopyPoint(u,a),canopyPoint(u,b),.058f,8);
    }
    // 有分枝的行道树，叶团采用三种色阶。街道两侧树池避开斑马线与候车亭。
    int seed=0;
    auto tree=[&](float x,float z,float scale){
        float phi=++seed*1.71f;
        box(walk,x,.09f,z,1.35f,.18f,1.35f);
        box(wood,x,.193f,z,1.12f,.04f,1.12f);
        streetCylinder(wood,{x,.17f,z},{x,3.15f*scale,z},.145f*scale,10);
        for(int k=0;k<7;k++){
            float a=k*2.4f+phi,r=scale*(.74f+.26f*std::sin(3*a));
            V3 p{x+std::cos(a)*r,(3.17f+.21f*k)*scale,z+std::sin(a)*r};
            streetCylinder(wood,{x,(1.66f+.13f*k)*scale,z},p,.068f*scale,7);
            streetOval(k<3?leaf:k<6?green:lime,p,{1.03f*scale,.93f*scale,scale},10,7);
            for(int j=0;j<3;j++){
                V3 q=add3(p,{.75f*std::cos(a+j),.39f*j-.32f,.73f*std::sin(a+j)});
                streetOval(j==2?lime:k%2?leaf:green,q,{.62f*scale,.55f*scale,.64f*scale},8,5);
            }
        }
        streetOval(lime,{x,4.62f*scale,z},{1.15f*scale,.955f*scale,1.22f*scale},11,6);
        for(int j=0;j<6;j++) streetOval(j%2?green:leaf,{x+.43f*std::cos(j*1.05f),.31f,z+.43f*std::sin(j*1.05f)},{.29f,.235f,.29f},7,4);
    };
    for(float x:{-15.f,-9.5f,-5.92f,8.81f,14.32f})tree(x,7.21f,1.18f);
    for(float x:{-14.f,-7.4f,6.67f,12.65f})tree(x,17.72f,1.04f);
    tree(3.72f,4.65f,.96f);
    tree(5.67f,-8.12f,1.11f);
    tree(11.37f,-6.88f,1.03f);
    tree(-12.52f,7.3f,.82f);
    for(float x:{1.55f,8.03f}){
        streetCylinder(dark,{x,0,8.29f},{x,.76f,8.29f},.067f,12);
        streetCylinder(yellow,{x,.57f,8.29f},{x,.69f,8.29f},.069f,12);
    }
    // 校准招牌背框，严守 A、D 仍在正面，避免遮挡边界样本。
    box(wood,-.415f,.751f,6,.053f,1.502f,1.21f);
    // 路灯顶盖与灯珠，可随光源一起移动。
    const size_t globeStart=white.positions.size(), capStart=dark.positions.size();
    lampDetails(white,dark,light);

    // #10～14 保留原有墙面、屋檐和木构件。#15 汇总标牌、绿化、车辆和展台。
    for(int i=0;i<5;++i){
        pieces[i].object=10+i;
        sc.meshes.push_back(std::move(pieces[i]));
    }
    Mesh accents;
    accents.name="street-accents";
    accents.object=15;
    accents.material=makeMaterial({1,1,1},{.045f,.045f,.045f},36,atlas);
    for(int i=5;i<int(pieces.size());++i){
        auto& m=pieces[i];
        const int base=int(accents.positions.size());
        if(&m==&white) lampStarts[0]=base+globeStart;
        if(&m==&dark) lampStarts[1]=base+capStart;
        const int ni=int(accents.normals.size());
        const int ti=int(accents.uvs.size());
        accents.positions.insert(accents.positions.end(),m.positions.begin(),m.positions.end());
        accents.normals.insert(accents.normals.end(),m.normals.begin(),m.normals.end());
        const bool panel=(&m==&signs);
        if(panel){
            accents.uvs.insert(accents.uvs.end(),m.uvs.begin(),m.uvs.end());
        }else{
            atlas->pixels[rows*atlas->width+i]=m.material.albedo;
            accents.uvs.push_back({(i+.5f)/atlas->width,(rows+.5f)/atlas->height});
        }
        for(auto face:m.faces){
            for(auto& c:face){
                c.position+=base;
                if(c.normal>=0)c.normal+=ni;
                c.uv=panel?ti+c.uv:ti;
            }
            accents.faces.push_back(face);
        }
    }
    sc.meshes.push_back(std::move(accents));
}
