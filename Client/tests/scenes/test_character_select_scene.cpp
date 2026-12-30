#include "Core/TextCodec.h"
#include "Network/Xor32Packet.h"
#include "Models/IModelLibrary.h"
#include "Scenes/CharacterSelectScene.h"

#include "FrontEnd/SessionState.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Bmd.h"
#include "Data/Models/Model.h"
#include "I18n/Catalog.h"
#include "Tables/PlayerModels.h"
#include "Tables/FilterWords.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Protocol/FrontEnd/CharacterCreate.h"
#include "Protocol/FrontEnd/CharacterDelete.h"
#include "Math/HalfLifeMath.h"
#include "Models/LogicalAccess.h"
#include "Models/Animation.h"
#include "Models/Skeleton.h"
#include "Models/Skinning.h"
#include "Render/BlendMode.h"
#include "Render/CanvasTransform.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "FrontEnd/CharacterSlots.h"
#include "FrontEnd/CreatePreview.h"
#include "Pets/DarkSpirit.h"
#include "Pets/HelperTable.h"
#include "Particles/Particles.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Particles/ParticleOwner.h"
#include "Particles/PortableParticleTrigonometry.h"
#include "Particles/SelectionParticleKernels.h"
#include "Tables/GameData.h"
#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"
#include "Tables/ModelSlot.h"
#include "Camera/SceneCameras.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Pets/PetHelperSteps.h"
#include "FrontEnd/SelectionState.h"
#include "Effects/ModelEffects.h"
#include "Kernel/ActorState.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Session/RuntimeStates.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/TickCount.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldState.h"
#include "Session/GamePanelSet.h"
#include "Session/ModuleStates.h"
#include "Kernel/WorldEntryResources.h"
#include "Models/Cloth.h"
#include "Protocol/Outgoing.h"
#include "Models/TextureMetadata.h"
#include "Terrain/GroundMarks.h"
#include "Models/ModelId.h"
#include "Assets/ModelTextureTable.h"
#include "Assets/TextureSets.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "Gui/GuiHost.h"
#include "Ui/MessageArea.h"
#include "FrontEnd/SelectionBar.h"
#include "Ui/Widget.h"
#include "Camera/GameCamera.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/WorldTerrain.h"

#include "Maps/MapId.h"
#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/EffectTextures.h"
#include "support/FakeClock.h"
#include "support/DocumentBar.h"
#include "support/FakeTextureStore.h"
#include "support/GateFiles.h"
#include "support/ItemFiles.h"
#include "support/ItemSetFiles.h"
#include "support/GoldenDir.h"
#include "support/CursorArt.h"
#include "support/CodedLetters.h"
#include "support/GuiFlushQuads.h"
#include "support/SkinDocuments.h"
#include "support/LongTexts.h"
#include "support/LetterMeasure.h"
#include "support/LiveScreenSettings.h"
#include "support/OptionsPanelHost.h"
#include "support/OddBatch.h"
#include "support/RecordedBytes.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"
#include "support/PlayerActors.h"
#include "support/SceneDataFiles.h"
#include "support/SkillFiles.h"
#include "support/SameBytes.h"
#include "support/ScenePrinters.h"
#include "support/SessionHarness.h"
#include "support/SyntheticModels.h"
#include "support/TestGameServer.h"
#include "support/TemporaryFolder.h"
#include "support/UiInput.h"
#include "support/BarArt.h"
#include "Chat/ChatRuntime.h"
#include "Ui/ChatInput.h"
#include "Ui/GameUiState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/TradeState.h"
#include "Render/GuiDrawList.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Client::Scenes::CharacterSelectScene: scene 4 with a ServerSession over a FakeSocket (support/SessionHarness.h), a
// one-triangle model library and the RecordingFrameTarget. The list is synthetic (support/CharacterPackets.h). Each
// character's draw against the trace is in GoldenCharacterDrawing.
namespace
{
using Client::Assets::SelectionTextureSet;
using Client::Assets::WindowTextureSet;
using Client::Core::PixelSize;
using Client::Data::Models::Mesh;
using Client::Data::Models::Model;
using Client::FrontEnd::CharacterSlotHeight;
using Client::FrontEnd::CharacterSlots;
using Client::FrontEnd::SessionState;
using Client::Input::InputEvent;
using Client::Input::InputState;
using Client::Input::Key;
using Client::Kernel::SceneId;
using Client::Models::ActionInfo;
using Client::Models::BoneKey;
using Client::Models::IModelLibrary;
using Client::Models::Skeleton;
using Client::Models::SkeletonBone;
using Client::Render::TextureSlot;
using Client::Scenes::CharacterSelectScene;
using Client::Scenes::SceneContext;
using Client::Tables::GameData;
using Client::Tests::CharacterEntryFields;
using Client::Tests::FakeTextureStore;
using Client::Tests::FrameEvent;
using Client::Tests::LoggedInSession;
using Client::Tests::RecordingFrameTarget;
using Client::Tests::TemporaryFolder;

using Kind = FrameEvent::Kind;

// Player.bmd with 48 bones and four actions of two equal keys, which advance one key per step: in the 3, the standing
// one, all at the origin; in the others, 100 higher. After the first step, the pose is the current action's, without
// blending with the previous one. And a one-triangle model, of bone 0, for any other number.
class FlatModels final : public IModelLibrary
{
public:
    // With `withWings`, the wings of equipment 0 (0x1a12) have a one-bone skeleton that rises 10 from one key to the
    // other, and are drawn.
    explicit FlatModels(bool withWings = false) : m_withWings(withWings)
    {
        SkeletonBone wingBone;
        wingBone.parent = -1;
        BoneKey low;
        low.rotation = Client::Math::AngleQuaternion({0.0f, 0.0f, 0.0f});
        BoneKey high = low;
        high.position = {0.0f, 0.0f, 10.0f};
        wingBone.actions = {{low, high}};
        m_wings.bones = {wingBone};
        m_wings.actions = {ActionInfo{.repeats = true, .speed = 0.0f, .keyCount = 2, .lockPositions = false}};
        SkeletonBone bone;
        bone.parent = -1;
        for (std::size_t action = 0; action < 4; ++action)
        {
            BoneKey key;
            key.rotation = Client::Math::AngleQuaternion({0.0f, 0.0f, 0.0f});
            key.position = {0.0f, 0.0f, action == 3 ? 0.0f : 100.0f};
            bone.actions.push_back({key, key});
        }
        m_body.bones.assign(48, bone);
        m_body.actions.assign(4, ActionInfo{.repeats = true, .speed = 1.0f, .keyCount = 2, .lockPositions = false});
        Mesh mesh;
        mesh.vertices = {{0, {0, 0, 0}}, {0, {1, 0, 0}}, {0, {0, 1, 0}}};
        mesh.normals = {{0, {0, 0, 1}, 0}};
        mesh.texCoords = {{0, 0}};
        mesh.triangles = {{3, {0, 1, 2, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
        mesh.textureName = "part.jpg";
        m_part.meshes = {mesh};
    }

    // Without the shadow (0x20b), which has its tests in CharacterDrawingTest: so the parts can be counted.
    [[nodiscard]] const Model* Find(Client::Models::ModelId model) const override
    {
        return model.Value() == 0x20b ? nullptr : &m_part;
    }
    [[nodiscard]] const Skeleton* SkeletonOf(Client::Models::ModelId model) const override
    {
        if (model.Value() == 0x20a)
        {
            return &m_body;
        }
        if (m_withRaven && model == Client::Tables::ModelIdOf(Client::Pets::DarkSpiritModel))
        {
            return &m_body;
        }
        if (m_withHelpers && (model == Client::Tables::ModelIdOf(Client::Pets::UniriaModel) ||
                              model == Client::Tables::ModelIdOf(Client::Pets::DinorantModel)))
        {
            return &m_body;
        }
        return m_withWings && model.Value() == 0x1a12 ? &m_wings : nullptr;
    }
    // The wings, which hang, and the parts go with their texture: 0x60b3d0 (DrawGameHanging and DrawPlayerParts) asks
    // for it. The body, without.
    [[nodiscard]] std::span<const TextureSlot> MeshTextures(Client::Models::ModelId model) const override
    {
        if (model.Value() == 0x1a12)
            return m_withWings ? std::span<const TextureSlot>(m_wingTextures) : std::span<const TextureSlot>{};
        if (model.Value() == 0x20a)
            return {};
        return m_partTextures;
    }
    // GameModels' effect textures: the particles and the sprites of world 54 ask for them.
    [[nodiscard]] std::optional<Client::Models::TextureMetadata>
    TextureMetadataOf(std::uint32_t selector) const override
    {
        return Client::Tests::EffectTextureMetadata(selector);
    }
    [[nodiscard]] std::optional<TextureSlot> TextureSlotOf(std::uint32_t selector) const override
    {
        return Client::Tests::EffectTextureSlot(selector);
    }
    [[nodiscard]] std::optional<glm::vec2> TextureSize(TextureSlot slot) const override
    {
        return Client::Tests::IsEffectTexture(slot.value) ? std::optional(glm::vec2(32.0f, 32.0f)) : std::nullopt;
    }

public:
    void EnableRaven()
    {
        m_withRaven = true;
    }

    // The body's skeleton also for the Uniria and the Dinorant (Skill\Rider01.bmd and Rider02.bmd).
    void EnableHelpers()
    {
        m_withHelpers = true;
    }

private:
    bool m_withWings;
    bool m_withRaven = false;
    bool m_withHelpers = false;
    std::array<TextureSlot, 1> m_wingTextures{TextureSlot{0x300}};
    std::array<TextureSlot, 1> m_partTextures{TextureSlot{0x301}};
    Skeleton m_body;
    Skeleton m_wings;
    Model m_part;
};

// Two synthetic characters in slots 0 and 3; the 3 locked if `locked`.
std::vector<CharacterEntryFields> TwoCharacters(bool locked = false)
{
    return {{0, "char0001"}, {3, "char0002", 1, static_cast<std::uint8_t>(locked ? 0x01 : 0x00)}};
}

void RetainLoginTerrain(Client::FrontEnd::SelectionState& selection)
{
    constexpr std::uint8_t LoginMap = 55;
    auto terrain = Client::Terrain::LoadWorldTerrain(Client::Tests::RepoDataDir(), LoginMap);
    ASSERT_TRUE(terrain.HasValue()) << terrain.Error();
    selection.RetainTerrain(Client::Maps::MapId{LoginMap}, std::move(terrain).Value());
}

// The selection with its world and its terrain, as main.cpp gives it: only then does 0x50ba30 draw the characters.
struct SelectionWithItsWorld
{
    SelectionWithItsWorld()
    {
        RetainLoginTerrain(selection);
    }

    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection{world, world.States().guild};
    Client::Models::ClothWorld cloth;
};

// `characters` with empty hands (0xfff: b0 and b1 at 0xff and the high nibbles of b11 and b12) and without wings or pet
// (without the helper's body, 0x444059): in the selection's world, what hangs asks FlatModels for skeletons it does
// not have.
std::vector<CharacterEntryFields> Bare(std::vector<CharacterEntryFields> characters)
{
    for (CharacterEntryFields& character : characters)
    {
        character.equipment[0] = 0xff;
        character.equipment[1] = 0xff;
        character.equipment[4] = 0x0f;
        character.equipment[11] = 0xf0;
        character.equipment[12] = 0xf0;
    }
    return characters;
}

// Two characters with wings 0 (0x1a12, b4's bits 2 and 3 at 0) and otherwise Bare.
std::vector<CharacterEntryFields> TwoWingedCharacters()
{
    std::vector<CharacterEntryFields> characters = Bare(TwoCharacters());
    for (CharacterEntryFields& character : characters)
        character.equipment[4] = 0x03;
    return characters;
}

// The vertices drawn with `texture`, in their order, out of every model pass of the frame: the world's terrain and
// objects go with their own textures.
std::vector<Client::Render::ModelVertex> VerticesOf(const std::vector<FrameEvent>& events, TextureSlot texture)
{
    std::vector<Client::Render::ModelVertex> found;
    for (const FrameEvent& event : events)
    {
        for (const Client::Render::ModelDrawCommand& command : event.modelCommands)
        {
            if (command.state.texture != std::optional{texture})
                continue;
            const auto first = event.modelVertices.begin() + static_cast<std::ptrdiff_t>(command.firstVertex);
            found.insert(found.end(), first, first + static_cast<std::ptrdiff_t>(command.vertexCount));
        }
    }
    return found;
}

// The characters' parts: FlatModels' one-triangle model, with its 0x301.
std::vector<Client::Render::ModelVertex> PartVertices(const std::vector<FrameEvent>& events)
{
    return VerticesOf(events, TextureSlot{0x301});
}

// The wings: FlatModels' 0x1a12, with its 0x300.
std::vector<Client::Render::ModelVertex> WingVertices(const std::vector<FrameEvent>& events)
{
    return VerticesOf(events, TextureSlot{0x300});
}

using Client::Tests::LetterMeasure;

// The process has one GUI host: the harnesses alive at once share the documents' one.
std::shared_ptr<Client::Tests::SkinDocuments> TheDocuments()
{
    static std::weak_ptr<Client::Tests::SkinDocuments> alive;
    std::shared_ptr<Client::Tests::SkinDocuments> documents = alive.lock();
    if (documents == nullptr)
    {
        documents = std::make_shared<Client::Tests::SkinDocuments>(Client::Core::PixelSize{640, 480},
                                                                   Client::Tests::CodedLettersFor);
        alive = documents;
    }
    return documents;
}

struct Harness
{
    explicit Harness(bool withSession = true, bool withWings = false, bool withTheMouse = false,
                     Client::FrontEnd::SelectionState* selectionState = nullptr,
                     Client::Kernel::WorldState* worldState = nullptr,
                     Client::Models::ClothWorld* sharedCloth = nullptr, bool withItemTable = true,
                     const Client::Kernel::WorldEntryResources* worldEntry = nullptr,
                     Client::Gui::GuiHost* gui = nullptr, Client::GameGui::IClientSettings* settings = nullptr)
        : log(sink, Client::Core::LogLevel::Debug), models(withWings),
          online(SessionWorld(selectionState, worldState, sharedCloth, worldEntry)), selection(selectionState),
          sharedRandom(sharedCloth)
    {
        Client::Tests::WriteTextureSet(folder.Path(), SelectionTextureSet);
        Client::Tests::WriteTextureSet(folder.Path(), WindowTextureSet);
        Client::Tests::WriteTextTable(folder.Path(), {{402, "no conecta"},
                                                      {434, "bloqueado"},
                                                      {401, "codigo invalido"},
                                                      {417, "cuenta bloqueada"},
                                                      {439, "char bloqueado"},
                                                      {436, "cuenta del ADM"},
                                                      {437, "el sitio"},
                                                      {471, "espere"},
                                                      {540, "Synthetic A"},
                                                      {559, "Synthetic B"},
                                                      {1654, "del gremio"},
                                                      {1711, "nivel alto"},
                                                      {1712, "borrar %s"},
                                                      {1713, "el codigo"},
                                                      {1714, "borrado"},
                                                      {390, "corto"},
                                                      {391, "simbolos"},
                                                      {457, "Operación"},
                                                      {458, "Synthetic Srv"},
                                                      {396, "limite"},
                                                      {1715, "filtrado"},
                                                      {1716, "rechazado"},
                                                      {1240, "General %d, Gladiador %d"}});
        Client::Tests::WriteFilterFile(folder.Path(), {"GM"}, Client::Tables::FilterNameChecksumKey,
                                       "Local/FilterName.bmd");
        Client::Tests::WriteSceneFile(folder.Path(), "Gate.bmd", Client::Tests::GateTableBytes({}));
        Client::Tests::WriteSceneFile(folder.Path(), "Local/Item.bmd", Client::Tests::EmptyItemTableBytes());
        Client::Tests::WriteEmptyItemSetFiles(folder.Path());
        Client::Tests::WriteEmptySkillFile(folder.Path());
        auto loaded = Client::Tables::LoadGameData(folder.Path());
        EXPECT_TRUE(loaded.HasValue());
        if (loaded.HasValue())
        {
            data = std::move(loaded).Value();
        }
        if (!withItemTable)
        {
            data.items.reset();
        }
        // One GUI host to the process: the one a test brings, or the documents' own.
        if (gui == nullptr)
            documents = TheDocuments();
        scene.emplace(
            SceneContext{.dataRoot = selection != nullptr ? Client::Tests::RepoDataDir() : folder.Path(),
                         .textures = store,
                         .log = log,
                         .clock = selection != nullptr ? &online.clock : nullptr,
                         .cloth = sharedCloth,
                         .input = withTheMouse ? &input : nullptr,
                         .camera = selection != nullptr || worldState != nullptr ? &camera : nullptr,
                         .cameraInput = selection != nullptr || worldState != nullptr ? &cameraInput : nullptr,
                         .selection = selection,
                         .world = worldState,
                         .textMeasure = &letters,
                         .worldEntry = worldEntry,
                         .states = &states,
                         .gui = gui != nullptr ? gui : documents->host.get(),
                         .settings = settings},
            data, models, withSession ? &online.session : nullptr);
    }

    // The login accepted and Enter: the scene asked for the list.
    void Enter()
    {
        ASSERT_NO_FATAL_FAILURE(online.LogIn());
        ASSERT_TRUE(scene->Enter().HasValue());
    }

    // And the list, and a step: the characters are in their places.
    void ReachTheChoice(bool locked = false)
    {
        ASSERT_NO_FATAL_FAILURE(ReachTheChoiceWith(TwoCharacters(locked)));
    }

    void ReachTheChoiceWith(const std::vector<CharacterEntryFields>& characters)
    {
        ASSERT_NO_FATAL_FAILURE(Enter());
        online.ReceiveTheList(characters);
        ASSERT_EQ(online.session.State(), SessionState::ChoosingCharacter);
        Step();
    }

    // A step with `bytes` from the GameServer, in clear.
    void Receive(const std::vector<std::byte>& bytes)
    {
        online.socket.reads = {bytes};
        Step();
    }

    void Tap(Key key)
    {
        Client::Tests::TapKey(input, key);
        Step();
    }

    // The F3 02 the client sent, without the XOR32.
    [[nodiscard]] std::vector<Client::Network::Packet> DeletesSent() const
    {
        return CharacterPacketsSent(0x02);
    }

    // The F3 of `subcode` the client sent, without the XOR32.
    [[nodiscard]] std::vector<Client::Network::Packet> CharacterPacketsSent(std::uint8_t subcode) const
    {
        Client::Network::PacketSerials serials;
        std::vector<Client::Network::Packet> found;
        for (const Client::Network::Packet& packet :
             Client::Tests::AsTheGameServerReceives(online.socket.sent, serials).packets)
        {
            if (packet.Opcode() != Client::Network::Opcode{0xF3})
            {
                continue;
            }
            Client::Network::Packet clear = Client::Network::Xor32Decode(packet);
            if (clear.Bytes().size() > 3 && clear.Bytes()[3] == std::byte{subcode})
            {
                found.push_back(std::move(clear));
            }
        }
        return found;
    }

    // The list with the classes that can be created up to `creatable` (pkt[4]).
    void ReachTheChoiceWithClasses(std::uint8_t creatable)
    {
        ASSERT_NO_FATAL_FAILURE(Enter());
        const std::vector<CharacterEntryFields> two = TwoCharacters();
        online.socket.reads = {
            Client::Tests::CharacterListBytes(two, static_cast<std::uint8_t>(two.size()), creatable)};
        static_cast<void>(online.session.Poll());
        ASSERT_EQ(online.session.State(), SessionState::ChoosingCharacter);
        Step();
    }

    void Type(const std::string& text)
    {
        Client::Tests::TypeText(input, text);
        Step();
    }

    void Step()
    {
        ASSERT_NO_FATAL_FAILURE(Poll());
        scene->Step(input);
        input.ConsumeEdges();
        ++steps;
    }

    // With a selection the session applies the replies to it, as App::GameClient's does.
    void Poll()
    {
        const auto polled = online.session.Poll();
        if (selection != nullptr)
        {
            ASSERT_TRUE(polled.HasValue()) << polled.Error();
        }
    }

    // The session's world when the scene has a selection: the test's resources, or the selection with the harness's
    // camera and models, on the test's world or the harness's (the selection's replies only touch the selection).
    const Client::Kernel::WorldEntryResources* SessionWorld(Client::FrontEnd::SelectionState* selectionState,
                                                            Client::Kernel::WorldState* worldState,
                                                            Client::Models::ClothWorld* sharedCloth,
                                                            const Client::Kernel::WorldEntryResources* worldEntry)
    {
        if (worldEntry != nullptr)
            return worldEntry;
        if (selectionState == nullptr)
            return nullptr;
        if (worldState == nullptr)
        {
            ownWorld = std::make_unique<Client::Kernel::WorldState>();
            worldState = ownWorld.get();
        }
        sessionWorld.emplace(
            Client::Kernel::WorldEntryResources{.world = *worldState,
                                                .selection = *selectionState,
                                                .dataRoot = Client::Tests::RepoDataDir(),
                                                .cloth = sharedCloth != nullptr ? *sharedCloth : ownCloth,
                                                .camera = camera,
                                                .cameraInput = cameraInput,
                                                .models = models,
                                                .log = log});
        return &*sessionWorld;
    }

    // The frame's events, with the selection's documents' flushes read as the quads and texts the ported windows drew.
    std::vector<FrameEvent> Frame()
    {
        if (documents && documents->host != nullptr)
            documents->host->Resize(target.Screen());
        auto& canvas = target.BeginFrame(std::chrono::milliseconds{40} * steps);
        scene->Render(canvas);
        target.Present();
        if (!documents)
            return target.frames.back().events;
        std::vector<FrameEvent> events =
            Client::Tests::GuiFlushesAsQuads(target.frames.back().events, documents->store, art);
        // A document's flush marks where the sprites went out for the GUI; the ported windows did not flush.
        bool afterTheModels = false;
        std::erase_if(events,
                      [&afterTheModels](const FrameEvent& e)
                      {
                          const bool drop = afterTheModels && e.kind == Kind::Flush;
                          afterTheModels = afterTheModels || e.kind == Kind::Models;
                          return drop;
                      });
        return events;
    }

    // Where the chest of the character in slot `slot` lands on screen, with the last frame's pass.
    [[nodiscard]] glm::vec2 OnScreen(std::uint8_t slot)
    {
        const std::vector<FrameEvent> events = Frame();
        const auto drawn = std::ranges::find(events, Kind::Models, &FrameEvent::kind);
        EXPECT_NE(drawn, events.end());
        const glm::vec3 feet = selection != nullptr ? selection->Slots()[slot].position
                                                    : glm::vec3(CharacterSlots[slot].position, CharacterSlotHeight);
        const glm::vec3 chest = feet + glm::vec3(0.0f, 0.0f, 60.0f);
        const std::optional<glm::vec2> projected = drawn->pass->Project(chest);
        EXPECT_TRUE(projected.has_value());
        return projected.value_or(glm::vec2(0.0f));
    }

    void ClickAt(glm::vec2 point)
    {
        Client::Tests::ClickAt(input, static_cast<int>(point.x), static_cast<int>(point.y));
        Step();
    }

    void PressEnter()
    {
        Client::Tests::PressKey(input, Key::Enter);
        Step();
        Client::Tests::ReleaseKey(input, Key::Enter);
        Step();
    }

    TemporaryFolder folder{"character-select-scene"};
    LetterMeasure letters;
    FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log;
    GameData data;
    FlatModels models;
    std::unique_ptr<Client::Kernel::WorldState> ownWorld;
    Client::Models::ClothWorld ownCloth;
    std::optional<Client::Kernel::WorldEntryResources> sessionWorld;
    LoggedInSession online;
    Client::Camera::GameCamera camera;
    Client::Camera::GameCameraInput cameraInput;
    Client::Kernel::StepTime time;
    Client::FrontEnd::SelectionState* selection;
    Client::Models::ClothWorld* sharedRandom;
    RecordingFrameTarget target;
    InputState input;
    std::int64_t steps = 0;
    Client::Session::ModuleStates states;
    // The selection's documents (front end Task 6), whose flushes the frames read as the quads of the ported windows.
    // They go after the scene's inputs and before the scene, which closes them.
    std::shared_ptr<Client::Tests::SkinDocuments> documents;
    Client::Tests::BarArt art = Client::Tests::SelectionDocumentsArt();
    std::optional<CharacterSelectScene> scene;
};

// 0x634c60 sends the F3 00 on going to scene 4: here, the scene on entering.
TEST(CharacterSelectSceneTest, EnterRequestsTheList)
{
    Harness tested;

    ASSERT_NO_FATAL_FAILURE(tested.Enter());

    EXPECT_EQ(tested.online.session.State(), SessionState::WaitingCharacterList);
}

// 0x6342c0 and 0x634680 leave before the 0x33: the scene draws nothing.
TEST(CharacterSelectSceneTest, DrawsNothingBeforeTheList)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.Enter());
    tested.Step();

    EXPECT_TRUE(tested.Frame().empty());
}

// 0x6342cb and 0x63469c compare [0x57678c0] with 0x33: an F1 12 leaves it below (0x0b..0x0d) and the selection, with
// its list and its characters, stops stepping and drawing; an F1 03 leaves it above (0x3f) and it goes on.
TEST(CharacterSelectSceneTest, AnAccountReplyBelowTheListsStateSleepsTheSelection)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    ASSERT_FALSE(tested.Frame().empty());

    tested.Receive(Client::Tests::Bytes({0xC1, 0x05, 0xF1, 0x12, 0x01}));

    EXPECT_EQ(tested.online.session.State(), SessionState::ChoosingCharacter);
    EXPECT_TRUE(tested.Frame().empty());
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());

    tested.Receive(Client::Tests::Bytes({0xC1, 0x05, 0xF1, 0x03, 0x00}));

    EXPECT_FALSE(tested.Frame().empty());
    EXPECT_FALSE(tested.scene->HoldsTheLastFrame());
}

// And from 0x33 on without the list: an F1 03 that arrives ahead of the F3 00 wakes the selection, which loads its
// world (0x6342d5 → 0x633f20) and draws it without characters; the list then builds them in it.
TEST(CharacterSelectSceneTest, AnAccountReplyAboveTheListsStateWakesTheSelectionWithoutItsList)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.Enter());
    tested.Step();
    ASSERT_TRUE(tested.Frame().empty());

    tested.Receive(Client::Tests::Bytes({0xC1, 0x05, 0xF1, 0x03, 0x00}));

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    EXPECT_EQ(tested.online.session.State(), SessionState::WaitingCharacterList);
    EXPECT_TRUE(with.selection.IsInitialized());
    EXPECT_FALSE(tested.Frame().empty());
    EXPECT_TRUE(PartVertices(tested.Frame()).empty());

    tested.online.ReceiveTheList(Bare(TwoCharacters()));
    tested.Step();

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    EXPECT_EQ(tested.online.session.AccountReplyState(), std::nullopt);
    EXPECT_FALSE(PartVertices(tested.Frame()).empty());
}

// And without 0x634680's true, 0x637700 does not present the frame (0x6385e1..0x6385f7): the clear is not seen and
// the login's last one stays. The scene holds the frame until a step saw the list, like the login with the connect
// (Q-C85): the list that arrived in a Poll without a step has not placed the characters yet.
TEST(CharacterSelectSceneTest, HoldsTheLastFrameUntilAStepSawTheList)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.Enter());
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());
    tested.Step();
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());

    tested.online.ReceiveTheList(TwoCharacters());
    ASSERT_EQ(tested.online.session.State(), SessionState::ChoosingCharacter);
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());
    tested.Step();
    EXPECT_FALSE(tested.scene->HoldsTheLastFrame());
}

// With a notice open before the list, MuRet shows it (AFailureBeforeTheListShowsTheNoticeToo): the frame is not held.
// Without a session there is no list to wait for.
TEST(CharacterSelectSceneTest, ANoticeOrNoSessionDoesNotHoldTheFrame)
{
    Harness failed;
    ASSERT_NO_FATAL_FAILURE(failed.Enter());
    failed.online.socket.peerClosed = true;
    failed.Step();
    ASSERT_EQ(failed.online.session.State(), SessionState::Failed);
    EXPECT_FALSE(failed.scene->HoldsTheLastFrame());

    Harness offline(false);
    ASSERT_TRUE(offline.scene->Enter().HasValue());
    EXPECT_FALSE(offline.scene->HoldsTheLastFrame());
}

// The selection bar (0x63ec00): the ornament, the untextured strip and the four buttons.
void ExpectTheBar(const std::vector<FrameEvent>& events, std::size_t first)
{
    ASSERT_GE(events.size(), first + 6);
    EXPECT_EQ(events[first].texture, std::optional<TextureSlot>{TextureSlot{0xe}});
    EXPECT_EQ(events[first + 1].texture, std::nullopt);
    for (std::size_t k = 0; k < 4; ++k)
    {
        EXPECT_EQ(events[first + 2 + k].texture,
                  std::optional<TextureSlot>{TextureSlot{static_cast<std::uint16_t>(0xf + k)}})
            << k;
    }
}

// The backgrounds, the end of the 2D, the world pass and the models, in 0x634680's order, and the UI on top: the bar
// (0x65fe00).
TEST(CharacterSelectSceneTest, DrawsInTheOrderOfTheOriginal)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());

    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_EQ(events.size(), 11u);
    EXPECT_EQ(events[0].kind, Kind::Quad);
    EXPECT_EQ(events[0].texture, std::optional<TextureSlot>{TextureSlot{0x717}});
    EXPECT_EQ(events[1].texture, std::optional<TextureSlot>{TextureSlot{0x718}});
    EXPECT_EQ(events[2].kind, Kind::Flush);
    EXPECT_EQ(events[3].kind, Kind::World);
    EXPECT_EQ(events[4].kind, Kind::Models);
    ExpectTheBar(events, 5);
}

// The backgrounds set their blend and color: the frame is the same whatever the last scene's left.
TEST(CharacterSelectSceneTest, TheBackgroundsAreTheSameWhateverTheLastFrameLeft)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    for (const Client::Render::BlendMode left : Client::Tests::OddBlends)
    {
        SCOPED_TRACE(static_cast<int>(left));
        Client::Tests::LeaveTheBatchOdd(tested.target, left);

        const std::vector<FrameEvent> events = tested.Frame();

        ASSERT_GE(events.size(), 2u);
        for (const std::size_t background : {0u, 1u})
        {
            EXPECT_EQ(events[background].kind, Kind::Quad);
            EXPECT_EQ(events[background].blend, Client::Render::BlendMode::Alpha);
            EXPECT_TRUE(events[background].alphaTest);
            for (const Client::Render::SpriteVertex& vertex : events[background].vertices)
                EXPECT_EQ(vertex.color, Client::Render::Color{});
        }
    }
}

// The render scale's mark: the backgrounds and the world pass are the scene; the bar is the interface.
TEST(CharacterSelectSceneTest, TheSelectionMarksTheSceneAfterItsWorld)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());

    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_GT(events.size(), 5u);
    EXPECT_EQ(tested.target.frames.back().sceneEnd, std::optional<std::size_t>{5});
    EXPECT_EQ(events[4].kind, Kind::Models);
}

// 0x634980: after the UI (0x65fe00), the game cursor at the WndProc's mouse, with the normal blend and in white.
// Before the list, 0x634680 leaves before getting there: no cursor.
TEST(CharacterSelectSceneTest, DrawsTheGameCursorAfterTheUi)
{
    Harness tested(true, false, true);
    Client::Tests::MoveMouse(tested.input, 100, 200);
    ASSERT_NO_FATAL_FAILURE(tested.Enter());
    tested.Step();
    EXPECT_TRUE(std::ranges::none_of(tested.Frame(), [](const FrameEvent& event)
                                     { return event.texture == std::optional<TextureSlot>{TextureSlot{2}}; }));

    tested.online.ReceiveTheList(TwoCharacters());
    tested.Step();
    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_EQ(events.size(), 12u);
    ExpectTheBar(events, 5);
    const FrameEvent& cursor = events.back();
    EXPECT_EQ(cursor.texture, std::optional<TextureSlot>{TextureSlot{2}});
    // (100, 200) of 640 × 480 is the WndProc's (100, 200): the quad goes from x 98 to 122.
    EXPECT_EQ(Client::Tests::LeftOf(cursor), 98.0f);
}

TEST(CharacterSelectSceneTest, OpensAndClosesItsCursor)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.Enter());
    EXPECT_TRUE(Client::Tests::DocumentOpen(*tested.documents->host, "cursor.rml"));

    tested.scene->Leave();

    EXPECT_FALSE(Client::Tests::DocumentOpen(*tested.documents->host, "cursor.rml"));
}

// Each character at its place from 0x4c20a0, on the ground of its world, with its turn: each part's triangle starts at
// the character's position.
TEST(CharacterSelectSceneTest, PlacesEachCharacterInItsSlot)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));

    const std::vector<Client::Render::ModelVertex> parts = PartVertices(tested.Frame());

    // Six one-triangle meshes per character: with equipment 0, the helmet is the 0x1012, which shows the class's head
    // (0x512930). Their bone stands 100 above the place in the world's action 1, at the character's scale.
    ASSERT_EQ(parts.size(), 2u * 6u * 3u);
    for (const auto& [first, slot] : {std::pair{0u, 0u}, std::pair{18u, 3u}})
    {
        const glm::vec3 position = parts[first].position;
        const float raised = 100.0f * with.world.Actors()[slot].scale;
        EXPECT_NEAR(position.x, CharacterSlots[slot].position.x, 1e-3f) << slot;
        EXPECT_NEAR(position.y, CharacterSlots[slot].position.y, 1e-3f) << slot;
        EXPECT_NEAR(position.z, with.selection.Slots()[slot].position.z + raised, 1e-3f) << slot;
    }
}

// Q-C233: the return from the game leaves the ground marks on, and the selection draws them on its terrain (0x634844 →
// 0x5fc260(0) → 0x549130) with their slot's components: Effect\blood01.tga (0x5e3), which the return keeps.
TEST(CharacterSelectSceneTest, DrawsTheGroundMarksTheGameLeftOn)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    auto& table = tested.states.assets.fauna.TextureTable();
    table.Bind(tested.store);
    ASSERT_TRUE(table
                    .Upload(Client::Data::Textures::LoadedTexture{
                        .slot = 0x5e3,
                        .texture = {.width = 4,
                                    .height = 4,
                                    .textureWidth = 4,
                                    .textureHeight = 4,
                                    .format = Client::Data::Textures::PixelFormat::Rgba,
                                    .pixels = std::vector<std::uint8_t>(4 * 4 * 4)}})
                    .HasValue());
    tested.states.terrain.groundMarks[17] = Client::Terrain::GroundMark{.live = true,
                                                                        .type = 0x5e3,
                                                                        .size = 0.65f,
                                                                        .position = with.selection.Slots()[0].position,
                                                                        .color = glm::vec3(0.1f, 0.0f, 0.0f),
                                                                        .alpha = 1.0f,
                                                                        .life = 60};

    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    EXPECT_FALSE(VerticesOf(events, TextureSlot{0x5e3}).empty());
    EXPECT_EQ(tested.states.terrain.groundMarks[17].life, 60);
}

// The click picks the one under the mouse (the picking with the pass's ray), and one over nobody, none (0x6342c0's
// -1).
TEST(CharacterSelectSceneTest, AClickChoosesTheOneUnderTheMouse)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());

    tested.ClickAt(tested.OnScreen(3));

    ASSERT_NE(tested.online.session.ChosenCharacter(), nullptr);
    EXPECT_EQ(tested.online.session.ChosenCharacter()->slot, 3);
    tested.ClickAt({5.0f, 5.0f});
    EXPECT_EQ(tested.online.session.ChosenCharacter(), nullptr);
}

// A character's light in the selection (06 § El color del personaje), with the mouse outside so that nobody has the
// outline and without the per-vertex light of 0x511290 (+0xe8), which would scale each corner by its normal: each
// slot's, the first 18 vertices of slot 0 and the others of slot 3.
std::pair<float, float> LightsAfterChoosing(std::uint8_t slot)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    EXPECT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    tested.ClickAt(tested.OnScreen(slot));
    Client::Tests::MoveMouse(tested.input, 5, 5);
    tested.Step();
    for (const std::size_t drawn : {0u, 3u})
        with.world.Actors()[drawn].byteE8 = 0;
    const std::vector<Client::Render::ModelVertex> parts = PartVertices(tested.Frame());
    EXPECT_EQ(parts.size(), 36u);
    return parts.size() == 36u ? std::pair{parts[0].color.red, parts[18].color.red} : std::pair{0.0f, 0.0f};
}

// 0x50ba30: the base is 0.4 plus +0xf4, and the chosen one has +0xf4 at 1 (0x634680).
TEST(SelectLightTest, ChosenIsBrighter)
{
    const auto [slot0, slot3] = LightsAfterChoosing(3);

    EXPECT_FLOAT_EQ(slot3, 1.4f);
    EXPECT_FLOAT_EQ(slot0, 0.5f);
}

// Slot 0's character is the "hero" (DAT_0743a170, object 0 since startup): in scene 4, 0x50ba30 gives it 0.5 plus
// +0xf4 (0x50d219), and the trace shows it: 1.5 with it chosen.
TEST(SelectLightTest, TheFirstSlotIsTheHero)
{
    const auto [slot0, slot3] = LightsAfterChoosing(0);

    EXPECT_FLOAT_EQ(slot0, 1.5f);
    EXPECT_FLOAT_EQ(slot3, 0.4f);
}

TEST(CharacterSelectSceneTest, EnterGoesToWorldLoading)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.PressEnter();
    EXPECT_EQ(tested.scene->Next(), std::nullopt);

    tested.ClickAt(tested.OnScreen(0));
    tested.PressEnter();

    EXPECT_EQ(tested.scene->Next(), SceneId::WorldLoading);
}

// 0x61cc50 on the way to the world (0x634461): 0x6070a0 (0x61cc7c) and 0x510f70(−1) (0x61cca3) leave nothing of the
// selection for the wait of the F3 03. An actor keyed 0xffff survives (Q-C212).
TEST(CharacterSelectSceneTest, EnteringTheWorldReleasesTheSelectionsObjectsPoolsAndActors)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    ASSERT_TRUE(world.Actors()[0].alive);
    ASSERT_TRUE(world.Actors()[3].alive);
    ASSERT_FALSE(world.Map().objects.empty());
    Client::Kernel::ActorState& kept = world.Actors()[7];
    kept.alive = true;
    kept.key = 0xffff;
    tested.online.session.ChooseCharacter(std::uint8_t{0});

    tested.PressEnter();

    ASSERT_EQ(tested.scene->Next(), SceneId::WorldLoading);
    EXPECT_FALSE(world.Actors()[0].alive);
    EXPECT_FALSE(world.Actors()[3].alive);
    EXPECT_TRUE(kept.alive);
    EXPECT_TRUE(world.Map().objects.empty());
    EXPECT_TRUE(std::ranges::none_of(world.Map().effects.Effects(),
                                     [](const Client::Effects::ModelEffect& effect) { return effect.alive; }));
    EXPECT_FALSE(world.Particles().Any());
}

// 0x63e9ce (the bar's release, 0x669d55): leaving the selection lets its next first notice replace the strip's text.
TEST(CharacterSelectSceneTest, LeavingReleasesTheBarsNoticeFlagAndKeepsItsText)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.Enter());
    world.States().chat.selectionNoticeTaken = true;
    world.States().chat.selectionNotice = "aviso";

    tested.scene->Leave();

    EXPECT_FALSE(world.States().chat.selectionNoticeTaken);
    EXPECT_EQ(world.States().chat.selectionNotice, std::optional<std::string>("aviso"));
}

// Q-C45: a short Enter, pressed and released in the same step, also enters. The original loses it if it falls between
// two GetAsyncKeyState reads; MuRet sees it, as in the login.
TEST(CharacterSelectSceneTest, AShortEnterAlsoEnters)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(tested.OnScreen(0));

    Client::Tests::TapKey(tested.input, Key::Enter);
    tested.Step();

    EXPECT_EQ(tested.scene->Next(), SceneId::WorldLoading);
}

// The double click on one picks it and enters (Q-C99: 0x640940's own clock).
TEST(CharacterSelectSceneTest, ADoubleClickEnters)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    const glm::vec2 point = tested.OnScreen(3);

    tested.ClickAt(point);
    tested.ClickAt(point);

    EXPECT_EQ(tested.scene->Next(), SceneId::WorldLoading);
    EXPECT_EQ(tested.online.session.ChosenCharacter()->slot, 3);
}

// At 60 the double click's clock (0x640940) keeps the wall time: two clicks 400 ms apart, 24 steps, still enter.
TEST(CharacterSelectSceneTest, AtSixtyADoubleClickKeepsItsHalfSecond)
{
    const auto world = std::make_unique<Client::Kernel::WorldState>();
    Client::Kernel::StepTime time(Client::Kernel::StepRate::Sixty);
    world->LendStepTime(time);
    Client::FrontEnd::SelectionState selection(*world, world->States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, world.get(), &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    const glm::vec2 point = tested.OnScreen(3);

    tested.ClickAt(point);
    for (int step = 0; step < 23; ++step)
    {
        time.Advance();
        tested.Step();
    }
    tested.ClickAt(point);

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    EXPECT_EQ(tested.scene->Next(), SceneId::WorldLoading);
}

// With bit 0x1 of the flags, notice 0x84 and no entry.
TEST(CharacterSelectSceneTest, ALockedCharacterShowsTheNotice)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice(true));
    tested.ClickAt(tested.OnScreen(3));

    tested.PressEnter();

    EXPECT_EQ(tested.scene->Next(), std::nullopt);
    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_TRUE(std::ranges::any_of(events, [](const FrameEvent& event)
                                    { return event.texture == std::optional<TextureSlot>{TextureSlot{0x727}}; }));
}

// 0x6342c0 does nothing before the list: a click from then is not the first of a double click.
TEST(CharacterSelectSceneTest, AClickBeforeTheListIsNotHalfADoubleClick)
{
    Harness shown;
    ASSERT_NO_FATAL_FAILURE(shown.ReachTheChoice());
    const glm::vec2 point = shown.OnScreen(3);
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.Enter());
    tested.ClickAt(point);
    tested.online.ReceiveTheList(TwoCharacters());
    tested.Step();
    (void)tested.Frame();

    tested.ClickAt(point);

    ASSERT_NE(tested.online.session.ChosenCharacter(), nullptr);
    EXPECT_EQ(tested.online.session.ChosenCharacter()->slot, 3);
    EXPECT_EQ(tested.scene->Next(), std::nullopt);
}

// With the notice open, the scene handles only the notice (Q-C84): a click on another one does not pick it.
TEST(CharacterSelectSceneTest, WithTheNoticeOpenAClickDoesNotChoose)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice(true));
    const glm::vec2 other = tested.OnScreen(0);
    tested.ClickAt(tested.OnScreen(3));
    tested.PressEnter();

    tested.ClickAt(other);

    ASSERT_NE(tested.online.session.ChosenCharacter(), nullptr);
    EXPECT_EQ(tested.online.session.ChosenCharacter()->slot, 3);
}

// If the frame has a notice's box (0x727, from the windows).
bool ShowsANotice(const std::vector<FrameEvent>& events)
{
    return std::ranges::any_of(events, [](const FrameEvent& event)
                               { return event.texture == std::optional<TextureSlot>{TextureSlot{0x727}}; });
}

// Q-C70: in the selection (the UI's mode 4), FD_CLOSE opens notice 0x70, as in the login, and its OK closes the game
// (Q-C69). The scene does not go back to the login.
TEST(CharacterSelectSceneTest, AFailedSessionShowsTheConnectNoticeAndItsOkQuits)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());

    tested.online.socket.peerClosed = true;
    tested.Step();

    ASSERT_EQ(tested.online.session.State(), SessionState::Failed);
    EXPECT_TRUE(ShowsANotice(tested.Frame()));
    EXPECT_EQ(tested.scene->Next(), std::nullopt);
    EXPECT_FALSE(tested.scene->WantsToQuit());
    Client::Tests::TapKey(tested.input, Key::Enter);
    tested.Step();
    EXPECT_TRUE(tested.scene->WantsToQuit());
}

// Without the list and with the notice open (the session fell), the notice has the cursor on top: the system one is
// hidden, and without this one the mouse could not be seen.
TEST(CharacterSelectSceneTest, TheNoticeBeforeTheListHasTheGameCursor)
{
    Harness tested(true, false, true);
    Client::Tests::MoveMouse(tested.input, 100, 200);
    ASSERT_NO_FATAL_FAILURE(tested.Enter());
    tested.online.socket.peerClosed = true;
    tested.Step();
    ASSERT_EQ(tested.online.session.State(), SessionState::Failed);
    ASSERT_FALSE(tested.scene->HoldsTheLastFrame());

    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_TRUE(ShowsANotice(events));
    ASSERT_FALSE(events.empty());
    EXPECT_EQ(events.back().texture, std::optional<TextureSlot>{TextureSlot{2}});
    EXPECT_EQ(Client::Tests::LeftOf(events.back()), 98.0f);
}

// The 0x70 that opens in a step is handled from the next one: an Enter of that step does not close the game before
// the notice is seen; with the list and before it.
TEST(CharacterSelectSceneTest, TheFailureNoticeIsSeenEvenWithAnEnterInItsStep)
{
    for (const bool withTheList : {true, false})
    {
        Harness tested;
        if (withTheList)
        {
            ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
        }
        else
        {
            ASSERT_NO_FATAL_FAILURE(tested.Enter());
        }
        tested.online.socket.peerClosed = true;
        tested.Tap(Key::Enter);

        EXPECT_FALSE(tested.scene->WantsToQuit()) << withTheList;
        EXPECT_TRUE(ShowsANotice(tested.Frame())) << withTheList;
        tested.Tap(Key::Enter);
        EXPECT_TRUE(tested.scene->WantsToQuit()) << withTheList;
    }
}

// Waiting for the list, the same: the notice is drawn even though the scene does not draw anything else yet.
TEST(CharacterSelectSceneTest, AFailureBeforeTheListShowsTheNoticeToo)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.Enter());

    tested.online.socket.peerClosed = true;
    tested.Step();

    ASSERT_EQ(tested.online.session.State(), SessionState::Failed);
    EXPECT_TRUE(ShowsANotice(tested.Frame()));
    EXPECT_EQ(tested.scene->Next(), std::nullopt);
}

// The vertices of the outline's second pass, at (0.7, 0.2, 0), and the first of them.
std::vector<Client::Render::ModelVertex> OutlineVertices(const std::vector<FrameEvent>& events)
{
    std::vector<Client::Render::ModelVertex> outline;
    for (const FrameEvent& event : events)
    {
        for (const Client::Render::ModelVertex& vertex : event.modelVertices)
        {
            if (vertex.color.red == 0.7f && vertex.color.green == 0.2f && vertex.color.blue == 0.0f)
                outline.push_back(vertex);
        }
    }
    return outline;
}

// The character under the mouse has the outline (0x510d00 with DAT_006c8e30): the six one-triangle meshes, in its
// place; the one next to it does not, and without the mouse over, nobody.
TEST(CharacterSelectSceneTest, TheOneUnderTheMouseIsOutlined)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    const glm::vec2 point = tested.OnScreen(3);

    Client::Tests::MoveMouse(tested.input, static_cast<int>(point.x), static_cast<int>(point.y));
    tested.Step();
    const std::vector<Client::Render::ModelVertex> outline = OutlineVertices(tested.Frame());

    ASSERT_EQ(outline.size(), 6u * 3u);
    EXPECT_NEAR(outline[0].position.x, CharacterSlots[3].position.x, 1e-2f);
    EXPECT_NEAR(outline[0].position.y, CharacterSlots[3].position.y, 1e-2f);
    Client::Tests::MoveMouse(tested.input, 5, 5);
    tested.Step();
    EXPECT_TRUE(OutlineVertices(tested.Frame()).empty());
}

// With the notice open, the UI has the mouse (+0x8de8) and 0x634680 does not call 0x59ec80: the outline stays on the
// last one under the mouse, even if the mouse leaves.
TEST(CharacterSelectSceneTest, WithTheNoticeOpenTheOutlineStaysWhereItWas)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters(true))));
    const glm::vec2 point = tested.OnScreen(3);
    tested.ClickAt(point);
    tested.PressEnter();
    ASSERT_TRUE(ShowsANotice(tested.Frame()));

    Client::Tests::MoveMouse(tested.input, 5, 5);
    tested.Step();

    const std::vector<Client::Render::ModelVertex> outline = OutlineVertices(tested.Frame());
    ASSERT_EQ(outline.size(), 6u * 3u);
    EXPECT_NEAR(outline[0].position.x, CharacterSlots[3].position.x, 1e-2f);
}

// 0x50ba30 advances the wings in each draw of an original frame (0x50df22's 0x509340 with +0x308: 0.25 keys, 1 in
// actions 0x1e and 0x1f): five draws later, slot 0's wings have risen.
TEST(CharacterSelectSceneTest, TheWingsMove)
{
    SelectionWithItsWorld with;
    Harness tested(true, true, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(TwoWingedCharacters()));
    const auto wingZ = [&tested]
    {
        const std::vector<Client::Render::ModelVertex> wings = WingVertices(tested.Frame());
        EXPECT_EQ(wings.size(), 2u * 3u);
        return wings.empty() ? 0.0f : wings.front().position.z;
    };
    const float before = wingZ();

    float after = before;
    for (int step = 0; step < 5; ++step)
    {
        tested.online.clock.Advance(std::chrono::milliseconds{40});
        tested.Step();
        after = wingZ();
    }

    EXPECT_GT(after, before);
}

TEST(CharacterSelectSceneTest, LeaveReleasesItsSlots)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.Enter());

    tested.scene->Leave();

    for (const std::uint16_t slot :
         {std::uint16_t{0xc}, std::uint16_t{0x717}, std::uint16_t{0x729}, std::uint16_t{0x727}})
    {
        EXPECT_NE(std::ranges::find(tested.store.released, slot), tested.store.released.end()) << slot;
    }
}

TEST(CharacterSelectSceneTest, WithoutASessionOnlyDraws)
{
    Harness tested(false);
    ASSERT_TRUE(tested.scene->Enter().HasValue());
    tested.Step();

    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_EQ(events.size(), 11u);
    EXPECT_EQ(events[0].texture, std::optional<TextureSlot>{TextureSlot{0x717}});
    EXPECT_TRUE(events[4].modelVertices.empty());
    ExpectTheBar(events, 5);
}

// The F3 01 reply with 1: char0003 of class 1 (0x20) and level 1, in `slot`.
std::vector<std::byte> CreatedBytes(std::uint8_t slot)
{
    std::vector<std::byte> created = Client::Tests::Bytes({0xC1, 0x13, 0xF3, 0x01, 0x01});
    const auto name = Client::Tests::NameBytes("char0003");
    created.insert(created.end(), name.begin(), name.end());
    for (const std::uint8_t value : {slot, std::uint8_t{1}, std::uint8_t{0}, std::uint8_t{0x20}})
    {
        created.push_back(std::byte{value});
    }
    return created;
}

// The connect button's quad (0x11): with one chosen and without the mouse, the normal frame.
FrameEvent ConnectQuad(const std::vector<FrameEvent>& events)
{
    const auto connect = std::ranges::find(events, std::optional<TextureSlot>{TextureSlot{0x11}}, &FrameEvent::texture);
    EXPECT_NE(connect, events.end());
    return connect == events.end() ? FrameEvent{} : *connect;
}

std::vector<std::string> TextsOf(const std::vector<FrameEvent>& events)
{
    std::vector<std::string> texts;
    for (const FrameEvent& event : events)
    {
        if (event.kind == Kind::Text)
        {
            texts.push_back(event.text.text);
        }
    }
    return texts;
}

bool Draws(const std::vector<FrameEvent>& events, std::string_view text)
{
    const std::vector<std::string> texts = TextsOf(events);
    return std::ranges::find(texts, text) != texts.end();
}

// The bar's buttons in 640 × 480: create at (22, 399), connect at (509, 399) and delete at (564, 399), 54 × 30.
constexpr glm::vec2 CreateButton{30.0f, 410.0f};
constexpr glm::vec2 ConnectButton{515.0f, 410.0f};
constexpr glm::vec2 DeleteButton{570.0f, 410.0f};

// The bar is not modal, but covers its rectangle (+0x8de8, 06 § La lógica): a click on it neither picks nor clears
// the choice (the outline stays on the last one, OverTheBarTheOutlineStaysWhereItWas).
TEST(CharacterSelectSceneTest, TheBarBlocksThePicking)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(tested.OnScreen(3));
    ASSERT_NE(tested.online.session.ChosenCharacter(), nullptr);

    tested.ClickAt({300.0f, 420.0f});

    ASSERT_NE(tested.online.session.ChosenCharacter(), nullptr);
    EXPECT_EQ(tested.online.session.ChosenCharacter()->slot, 3);
    tested.ClickAt({300.0f, 390.0f});
    EXPECT_EQ(tested.online.session.ChosenCharacter(), nullptr);
}

// The bar's build (0x63e820) looks at the list's flags once: with bit 0x10 in any, texts 436 and 437; without it,
// not.
TEST(CharacterSelectSceneTest, ABlockedAccountShowsItsTexts)
{
    Harness blocked;
    ASSERT_NO_FATAL_FAILURE(blocked.ReachTheChoiceWith({{0, "char0001"}, {3, "char0002", 1, 0x10}}));
    const std::vector<FrameEvent> events = blocked.Frame();
    EXPECT_TRUE(Draws(events, "cuenta del ADM"));
    EXPECT_TRUE(Draws(events, "el sitio"));

    Harness free;
    ASSERT_NO_FATAL_FAILURE(free.ReachTheChoiceWith({{0, "char0001"}, {3, "char0002", 1, 0x0f}}));
    EXPECT_FALSE(Draws(free.Frame(), "cuenta del ADM"));
}

// Connect is Enter's (0x633c10): without a chosen one it is disabled; with one, it enters.
TEST(CharacterSelectSceneTest, TheConnectButtonEnters)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(ConnectButton);
    EXPECT_EQ(tested.scene->Next(), std::nullopt);

    tested.ClickAt(tested.OnScreen(3));
    tested.ClickAt(ConnectButton);

    EXPECT_EQ(tested.scene->Next(), std::optional{SceneId::WorldLoading});
}

// The top v of the create button in the frame: frame 3 (disabled) lowers the texture.
float CreateButtonTop(const std::vector<FrameEvent>& events)
{
    const auto create = std::ranges::find(events, std::optional<TextureSlot>{TextureSlot{0xf}}, &FrameEvent::texture);
    EXPECT_NE(create, events.end());
    if (create == events.end())
    {
        return 0.0f;
    }
    return std::ranges::min(create->vertices, {}, &Client::Render::SpriteVertex::v).v;
}

// 0x63eb40: create, with a free place of the five. With the five, the disabled frame.
TEST(CharacterSelectSceneTest, CreateIsDisabledWithFiveCharacters)
{
    Harness two;
    ASSERT_NO_FATAL_FAILURE(two.ReachTheChoice());
    two.Step();
    Harness five;
    ASSERT_NO_FATAL_FAILURE(
        five.ReachTheChoiceWith({{0, "char0001"}, {1, "char0002"}, {2, "char0003"}, {3, "char0004"}, {4, "char0005"}}));
    five.Step();

    EXPECT_GT(CreateButtonTop(five.Frame()), CreateButtonTop(two.Frame()));
}

// 0x63edf0: a guild member is not deleted (the 0x92), and the notice closes with its OK.
TEST(CharacterSelectSceneTest, AGuildMemberIsNotDeleted)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({{0, "char0001"}, {3, "char0002", 1, 0, 0, {}, 0x80}}));
    tested.ClickAt(tested.OnScreen(3));

    tested.ClickAt(DeleteButton);

    EXPECT_TRUE(Draws(tested.Frame(), "del gremio"));
    tested.Tap(Key::Enter);
    EXPECT_FALSE(ShowsANotice(tested.Frame()));
    EXPECT_TRUE(tested.DeletesSent().empty());
}

// Level 80 or more, in a group not named like text 559, the 0x83. The harness's chosen server is 400, of group 20
// (text 1829, which is missing: empty).
TEST(CharacterSelectSceneTest, AHighLevelOneOutsideTheFreeGroupIsNotDeleted)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({{0, "char0001"}, {3, "char0002", 80}}));
    tested.ClickAt(tested.OnScreen(3));

    tested.ClickAt(DeleteButton);

    EXPECT_TRUE(Draws(tested.Frame(), "nivel alto"));
}

// The whole deletion: the confirmation with the name (0x5e), the code (0x5f, digits only and with the text field),
// the F3 02 with the name and the code and the "wait" (0x5d), and with reply 1, the 0x60: the character leaves and
// nobody stays chosen.
TEST(CharacterSelectSceneTest, ADeletionAsksTheCodeAndSendsIt)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    tested.ClickAt(tested.OnScreen(3));

    tested.ClickAt(DeleteButton);
    EXPECT_TRUE(Draws(tested.Frame(), "borrar char0002"));
    EXPECT_FALSE(tested.scene->WantsTextInput());
    tested.Tap(Key::Enter);
    EXPECT_TRUE(Draws(tested.Frame(), "el codigo"));
    EXPECT_TRUE(tested.scene->WantsTextInput());
    Client::Tests::TypeText(tested.input, "12a34");
    tested.Step();
    tested.Tap(Key::Enter);

    EXPECT_EQ(tested.online.session.State(), SessionState::WaitingDeleteResult);
    const std::vector<Client::Network::Packet> deletes = tested.DeletesSent();
    ASSERT_EQ(deletes.size(), 1u);
    const auto expected = Client::Protocol::FrontEnd::WriteCharacterDelete(
        Client::Tests::NameBytes("char0002"), Client::Protocol::FrontEnd::DeleteCodeFromText("1234"));
    EXPECT_TRUE(Client::Tests::SameBytes(deletes[0].Bytes(), Client::Network::Xor32Decode(expected.packet).Bytes()));
    EXPECT_TRUE(Draws(tested.Frame(), "espere"));
    EXPECT_FALSE(tested.scene->WantsTextInput());

    tested.Receive(Client::Tests::Bytes({0xC1, 0x05, 0xF3, 0x02, 0x01}));

    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_TRUE(Draws(events, "borrado"));
    EXPECT_EQ(tested.online.session.ChosenCharacter(), nullptr);
    const std::vector<Client::Render::ModelVertex> parts = PartVertices(events);
    ASSERT_EQ(parts.size(), 6u * 3u);
    EXPECT_NEAR(parts[0].position.x, CharacterSlots[0].position.x, 1e-3f);
    tested.Tap(Key::Enter);
    EXPECT_FALSE(ShowsANotice(tested.Frame()));
}

// The name stays in the server's bytes in the list and in the F3 02; the question is read. The frame notes its texts in
// windows-1252, which has this letter at another byte.
TEST(CharacterSelectSceneTest, TheDeletionNamesTheCharacterInTheServersEncoding)
{
    SelectionWithItsWorld with;
    with.world.Encodings().server = Client::Core::TextEncoding::Windows1257;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    std::vector<CharacterEntryFields> characters = Bare(TwoCharacters());
    characters.back().name = "\xb8sten";
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(characters));
    tested.ClickAt(tested.OnScreen(3));

    tested.ClickAt(DeleteButton);

    EXPECT_TRUE(Draws(tested.Frame(), Client::Tests::RecordedBytes("borrar østen")));
}

// The trapezoid the selection's draw leaves: that of its fixed point on the 54, with its camera, sized by `width`.
Client::Terrain::TerrainPolygon SelectionPolygon(int width = 640)
{
    return Client::Terrain::TerrainPolygonOf(Client::Terrain::CullingScene::CharacterSelect, 54,
                                             Client::Camera::SelectionCullingPoint,
                                             Client::Camera::SelectionCamera().angles.z, width);
}

// 0x63475c: each frame of the original, after the camera (0x6346ca), 0x5fbb00 leaves in the globals the trapezoid of
// the selection's fixed point (0x6346b5..0x6346c3), which is no character, and the effective level's transition
// (0x5fb731) with the level the camera asked for, at 0. Every draw is a frame of the original and writes them again.
TEST(CharacterSelectSceneTest, EachFrameLeavesTheTrapezoidOfItsFixedPoint)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.states.camera.trapezoidLevel.effectiveLevel = 3;

    static_cast<void>(tested.Frame());

    const Client::Terrain::TerrainPolygon expected = SelectionPolygon();
    EXPECT_EQ(tested.states.camera.trapezoidLevel.effectiveLevel, 0);
    EXPECT_EQ(tested.states.camera.trapezoid.x, expected.x);
    EXPECT_EQ(tested.states.camera.trapezoid.y, expected.y);
    EXPECT_FALSE(tested.states.camera.trapezoid.everything);

    tested.states.camera.trapezoid = {};
    tested.states.camera.trapezoidLevel.effectiveLevel = 3;
    static_cast<void>(tested.Frame());
    EXPECT_EQ(tested.states.camera.trapezoid.x, expected.x);
    EXPECT_EQ(tested.states.camera.trapezoidLevel.effectiveLevel, 0);
    EXPECT_EQ(tested.scene->Failure(), std::nullopt);
}

// ADR 0031: on a wide screen the selection's trapezoid and block range widen with its pass's picture, so the trees and
// the grass past the 4:3 sides draw and take their light; at 4:3 both stay the original's.
TEST(CharacterSelectSceneTest, AWideScreenWidensTheTrapezoidAndTheRange)
{
    constexpr PixelSize Wide{1920, 1080};
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    static_cast<void>(tested.Frame());
    const Client::Terrain::TerrainRange fourThree = tested.states.terrain.dynamicLight.Range();

    tested.target.SetScreen(Wide);
    static_cast<void>(tested.Frame());

    const std::int32_t width = Client::Terrain::CullingWidthOf(
        640, Client::Render::ScreenLayout::For(Wide).SceneViewport(Client::Camera::WorldViewport),
        Client::Camera::WorldViewport.height);
    EXPECT_GT(width, 640);
    const Client::Terrain::TerrainPolygon expected = SelectionPolygon(width);
    EXPECT_EQ(tested.states.camera.trapezoid.x, expected.x);
    EXPECT_EQ(tested.states.camera.trapezoid.y, expected.y);
    const Client::Terrain::TerrainRange wide = tested.states.terrain.dynamicLight.Range();
    EXPECT_LE(wide.firstX, fourThree.firstX);
    EXPECT_GE(wide.lastX, fourThree.lastX);
    EXPECT_LE(wide.firstY, fourThree.firstY);
    EXPECT_GE(wide.lastY, fourThree.lastY);
    EXPECT_GT((wide.lastX - wide.firstX) + (wide.lastY - wide.firstY),
              (fourThree.lastX - fourThree.firstX) + (fourThree.lastY - fourThree.firstY));
    EXPECT_EQ(tested.scene->Failure(), std::nullopt);
}

// 0x6342f9 walks the 400 places, also a living one that did not come in the list of five. Its model, not loaded, is
// 0x5769ad8's zero record: 0x4f9580 does not advance the frame and 0x505de0 builds the box and leaves.
TEST(CharacterSelectSceneTest, TheCommonStepVisitsLivingActorsOutsideTheList)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    ASSERT_FALSE(tested.scene->Failure().has_value());
    auto& other = world.Actors()[7];
    other.alive = true;
    other.type = 0xf1;
    constexpr std::uint32_t Seed = 16;
    cloth.random = Client::Crt::CrtRandom(Seed);
    cloth.logicSteps = 77;

    tested.Step();

    EXPECT_EQ(tested.scene->Failure(), std::nullopt);
    // The 0xf1 falls (0x4fb910, without rand(): the login's floor raises it and +0xe4 bounces) and its frame stays at
    // 0.
    EXPECT_EQ(other.floatE4, static_cast<float>(-6.0 * static_cast<double>(-0.4f)));
    EXPECT_EQ(other.animation.frame, 0.0f);
    EXPECT_EQ(cloth.logicSteps, 78);
    // The step's 32 rand() without it and the 24 of its step.
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 32 + 24).State());
}

TEST(CharacterSelectSceneTest, TheFirstNativeStepConstructsBothPreviewsAndResetsOnlyEightOwnLevels)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    auto& own = world.OwnCharacter();
    own.byte6a = 3;
    own.words6c.fill(7);
    for (auto& item : own.equipment)
    {
        item.id = 9;
        item.occupied = 1;
        item.scalar1Low = 31;
        item.flags1b = 17;
    }
    for (auto& item : world.Inventory().cells)
    {
        item.id = 9;
        item.occupied = 1;
        item.flags1b = 17;
    }
    world.Inventory().secondCells[0].id = 7;
    world.Inventory().secondCells[0].occupied = 2;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);

    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));

    ASSERT_FALSE(tested.scene->Failure().has_value());
    const auto& preview = tested.scene->PreviewActor();
    EXPECT_TRUE(preview.alive);
    EXPECT_EQ(preview.type, 0xa9u);
    EXPECT_EQ(preview.kind, 0u);
    EXPECT_EQ(preview.revision, 2u);
    EXPECT_EQ(preview.stepStamp, 0) << "637f91 incrementa después del constructor";
    EXPECT_EQ(preview.animation.action, 1u);
    EXPECT_FLOAT_EQ(preview.animation.frame, 0.6f);
    EXPECT_EQ(own.byte6a, 0u);
    EXPECT_EQ(own.words6c, (std::array<std::uint32_t, 16>{}));
    for (std::size_t slot = 0; slot < own.equipment.size(); ++slot)
    {
        EXPECT_EQ(own.equipment[slot].id, Client::Kernel::EmptyOwnItemId);
        EXPECT_EQ(own.equipment[slot].occupied, 0u);
        EXPECT_EQ(own.equipment[slot].scalar1Low, slot < 8 ? 0u : 31u);
        EXPECT_EQ(own.equipment[slot].flags1b, 17u);
    }
    for (const auto& item : world.Inventory().cells)
    {
        EXPECT_EQ(item.id, Client::Kernel::EmptyOwnItemId);
        EXPECT_EQ(item.occupied, 0);
        EXPECT_EQ(item.flags1b, 17u);
    }
    EXPECT_EQ(world.Inventory().secondCells[0].id, 7u);
    EXPECT_EQ(world.Inventory().secondCells[0].occupied, 2);
    // Constructors 56, emptying 3848, own record 3848, preview 19, particles 2 and finally cloth 9; before, the 65536
    // of the grass (0x5f8300) of the 54's load (0x61a560), which creates no objects with rand().
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(1, 3934 + 3848 + 65536).State());
}

// 0x5bc0f1/0x5bc102: both masks are queried in order; the only active mode sends a 31 before the trade.
TEST(CharacterSelectSceneTest, TheFirstStepClosesEitherSiegeWeaponBetweenInventoryAndTradeReset)
{
    for (const std::uint8_t mode : {std::uint8_t{1}, std::uint8_t{2}})
    {
        auto world = std::make_unique<Client::Kernel::WorldState>();
        Client::FrontEnd::SelectionState selection(*world, world->States().guild);
        Client::Models::ClothWorld cloth;
        ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
        FlatModels models;
        Client::Camera::GameCamera camera;
        Client::Camera::GameCameraInput cameraInput;
        Client::Tests::RecordingSink sink;
        Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
        Client::Kernel::WorldEntryResources resources{.world = *world,
                                                      .selection = selection,
                                                      .dataRoot = {},
                                                      .cloth = cloth,
                                                      .camera = camera,
                                                      .cameraInput = cameraInput,
                                                      .models = models,
                                                      .log = log};
        auto& runtime = world->States();
        world->Panels().delegated.siegeWeapon = mode;
        world->Panels().delegated.siegeGate = 1;
        runtime.castleSiege.siegeBattleUi.weaponChoice = 2;
        world->Trade().changed = 1;
        world->Trade().ownGrid[0].id = 7;
        world->Trade().ownGrid[0].occupied = 1;
        world->Inventory().cells[0].id = 9;
        world->Inventory().cells[0].occupied = 1;
        world->OwnCharacter().equipment[0].scalar1Low = 31;
        std::vector<Client::Protocol::Outgoing> sent;
        resources.sendGamePacket = [&](Client::Protocol::Outgoing packet)
        {
            EXPECT_EQ(world->Panels().delegated.siegeWeapon, mode); // The 31 precedes 0x44dcf0.
            EXPECT_EQ(world->Inventory().cells[0].id, Client::Kernel::EmptyOwnItemId);
            EXPECT_EQ(world->Inventory().cells[0].occupied, 0);
            EXPECT_EQ(world->Trade().changed, 1);
            EXPECT_EQ(world->Trade().ownGrid[0].id, 7);
            EXPECT_EQ(world->OwnCharacter().equipment[0].scalar1Low, 31u); // The own reset comes after.
            sent.push_back(std::move(packet));
        };
        const Client::Session::GamePanelSet panels(resources, {.send = resources.sendGamePacket});
        Harness tested(true, false, false, &selection, world.get(), &cloth, true, &resources);

        ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));

        ASSERT_FALSE(tested.scene->Failure().has_value());
        ASSERT_EQ(sent.size(), 1u);
        EXPECT_TRUE(Client::Tests::SameBytes(sent.front().packet.Bytes(), Client::Tests::Bytes({0xc1, 3, 0x31})));
        EXPECT_EQ(world->Panels().delegated.siegeWeapon, 0);
        EXPECT_EQ(runtime.castleSiege.siegeBattleUi.weaponChoice, 0);
        EXPECT_EQ(world->Panels().delegated.siegeGate, 1); // 0x5bbe10 only queries the two weapons.
        EXPECT_EQ(world->Trade().changed, 0);
        EXPECT_EQ(world->Trade().ownGrid[0].id, Client::Kernel::EmptyOwnItemId);
        EXPECT_EQ(world->OwnCharacter().equipment[0].scalar1Low, 0u);
        EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(1, 3934 + 3848 + 65536).State());
    }
}

// 0x634199..0x634227: the first step with the list clears the dialog fields (0x77f3b68..0x77f3b6a), opens the chat
// field, empties the old area with 120 entries and, with the two numbers of pkt[5] (the low and the high), writes the
// 1240 as system and without a name.
TEST(CharacterSelectSceneTest, TheFirstStepEmptiesTheMessagesAndWritesTheAccountNotice)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    Client::Session::RuntimeStates& runtime = world.States();
    runtime.chat.area.rows[3].text = "viejo";
    runtime.chat.area.count = 4;
    world.ChatInput().dialogFieldOn = true;
    world.ChatInput().otherInput = true;
    world.ChatInput().moneyField = 1;

    ASSERT_NO_FATAL_FAILURE(tested.Enter());
    tested.online.socket.reads = {Client::Tests::CharacterListBytes({}, 0, 0, 0x21)};
    tested.Step();

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    EXPECT_FALSE(world.ChatInput().dialogFieldOn);
    EXPECT_FALSE(world.ChatInput().otherInput);
    EXPECT_EQ(world.ChatInput().moneyField, 0);
    EXPECT_TRUE(world.GameUi().chatOpen);
    const Client::Ui::MessageAreaState& area = runtime.chat.area;
    ASSERT_EQ(area.count, static_cast<std::int32_t>(Client::Ui::MessageAreaRows));
    EXPECT_EQ(area.rows[3].text, "");
    EXPECT_EQ(area.rows.back().name, "");
    EXPECT_EQ(area.rows.back().text, "General 1, Gladiador 2");
    EXPECT_EQ(area.rows.back().type, Client::Ui::SystemMessage);
}

// With pkt[5] at 0, only the empty entries.
TEST(CharacterSelectSceneTest, WithoutNumbersThereIsNoAccountNotice)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);

    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    EXPECT_TRUE(world.GameUi().chatOpen);
    EXPECT_EQ(world.States().chat.area.rows.back().text, "");
}

// 0x633f91 empties slot 7 before 0x4fd5f0 queries its item at 0x54efe0.
TEST(CharacterSelectSceneTest, TheFirstSelectionEmptiesTheEquipmentBeforeTheBodyReadsItemBmd)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth, false);

    CharacterEntryFields hero;
    hero.equipment[4] = 3; // Pet NONE: this test reaches the actor's tables, not the helper 0x6342f4.
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({hero}));

    ASSERT_FALSE(tested.scene->Failure().has_value());
    EXPECT_EQ(world.OwnCharacter().equipment[7].id, Client::Kernel::EmptyOwnItemId);
    EXPECT_FLOAT_EQ(tested.scene->PreviewActor().animation.frame, 0.6f);
}

TEST(CharacterSelectSceneTest, TheLoadedItemTableLetsTheFirstHeroReachThePreviewStep)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);

    CharacterEntryFields hero;
    hero.equipment[4] = 3;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({hero}));

    ASSERT_FALSE(tested.scene->Failure().has_value());
    EXPECT_FLOAT_EQ(tested.scene->PreviewActor().animation.frame, 0.6f);
    EXPECT_EQ(world.OwnCharacter().equipment[7].id, Client::Kernel::EmptyOwnItemId);
    EXPECT_TRUE(world.Actors()[0].seen);
}

TEST(CharacterSelectSceneTest, ThePreviewAdvancesClosedTwiceUnderItsWindowAndOnceUnderANotice)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, true, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    EXPECT_FLOAT_EQ(tested.scene->PreviewActor().animation.frame, 0.6f);
    tested.Step();
    EXPECT_FLOAT_EQ(tested.scene->PreviewActor().animation.frame, 1.2f);
    tested.ClickAt(CreateButton);
    const float opened = tested.scene->PreviewActor().animation.frame;
    tested.Step();
    EXPECT_FLOAT_EQ(tested.scene->PreviewActor().animation.frame, opened + 1.2f);
    tested.Type("abc");
    tested.Tap(Key::Enter);
    ASSERT_TRUE(Draws(tested.Frame(), "corto"));
    const float notice = tested.scene->PreviewActor().animation.frame;

    tested.Step();

    ASSERT_FALSE(tested.scene->Failure().has_value());
    EXPECT_FLOAT_EQ(tested.scene->PreviewActor().animation.frame, notice + 0.6f);
}

TEST(CharacterSelectSceneTest, ThePreviewHeadBelongsToTheDurableSelectionBeforeTheNextList)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    selection.PreviewActor().headTurn.angles = {17.0f, 23.0f};
    selection.PreviewActor().headTurn.target = {61.0f, 83.0f};
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);

    ASSERT_NO_FATAL_FAILURE(tested.Enter());

    EXPECT_EQ(&tested.scene->PreviewActor(), &selection.PreviewActor());
    EXPECT_EQ(tested.scene->PreviewActor().headTurn.angles, (glm::vec2{17.0f, 23.0f}));
    EXPECT_EQ(tested.scene->PreviewActor().headTurn.target, (glm::vec2{61.0f, 83.0f}));
}

TEST(CharacterSelectSceneTest, ThePreviewSortsBeforeBothGlobalWindsAndTheStepCounter)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    constexpr std::uint32_t Seed = 16;
    cloth.random = Client::Crt::CrtRandom(Seed);
    cloth.logicSteps = 41;
    auto& preview = selection.PreviewActor();
    preview.animation.action = 1;
    preview.animation.frame = 0;
    preview.headTurn = {};

    tested.Step();

    ASSERT_FALSE(tested.scene->Failure());
    // Rand 18..20: 26176, 32288, 30626. The head draws before both winds.
    EXPECT_EQ(preview.headTurn.target, (glm::vec2{328.0f, 346.0f}));
    EXPECT_FLOAT_EQ(preview.headTurn.angles.x, 353.6f);
    EXPECT_FLOAT_EQ(preview.headTurn.angles.y, 357.2f);
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 32).State());
    EXPECT_EQ(cloth.logicSteps, 42);
    EXPECT_NE(world.Particles().Wind().wind, glm::vec2(0.0f));
}

// At 60 the cloth's wind and the logic step count (0x637cec) go on the 40 ms marks: after a second, where the
// original's 25 steps leave them.
TEST(CharacterSelectSceneTest, AtSixtyTheClothWindCountsTheOriginalSteps)
{
    const auto stepsOfASecondAt = [](Client::Kernel::StepRate rate)
    {
        const auto world = std::make_unique<Client::Kernel::WorldState>();
        Client::Kernel::StepTime time(rate);
        world->LendStepTime(time);
        Client::FrontEnd::SelectionState selection(*world, world->States().guild);
        Client::Models::ClothWorld cloth;
        EXPECT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
        Harness tested(true, false, false, &selection, world.get(), &cloth);
        EXPECT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
        const std::int32_t before = cloth.logicSteps;
        for (int step = 0; step < static_cast<int>(rate); ++step)
        {
            time.Advance();
            tested.Step();
        }
        EXPECT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
        return cloth.logicSteps - before;
    };

    EXPECT_EQ(stepsOfASecondAt(Client::Kernel::StepRate::Original), 25);
    EXPECT_EQ(stepsOfASecondAt(Client::Kernel::StepRate::Sixty), 25);
}

// At 60 the 54's objects (0x6342ef → 0x606560) take the world's time: their animations (0x604cb2) go as far in a
// second as in the original's 25 steps.
TEST(CharacterSelectSceneTest, AtSixtyTheObjectsAnimateAsFarEachSecond)
{
    const auto framesAfterASecondAt = [](Client::Kernel::StepRate rate)
    {
        const auto world = std::make_unique<Client::Kernel::WorldState>();
        Client::Kernel::StepTime time(rate);
        world->LendStepTime(time);
        Client::FrontEnd::SelectionState selection(*world, world->States().guild);
        Client::Models::ClothWorld cloth;
        EXPECT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
        Harness tested(true, false, false, &selection, world.get(), &cloth);
        EXPECT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
        static_cast<void>(tested.Frame());
        std::vector<float> before;
        for (const Client::Kernel::WorldObject& object : world->Map().objects)
            before.push_back(object.animation.frame);
        for (int step = 0; step < static_cast<int>(rate); ++step)
        {
            time.Advance();
            tested.Step();
        }
        EXPECT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
        std::vector<float> advanced;
        for (std::size_t index = 0; index < before.size(); ++index)
            advanced.push_back(world->Map().objects[index].animation.frame - before[index]);
        return advanced;
    };

    const std::vector<float> original = framesAfterASecondAt(Client::Kernel::StepRate::Original);
    const std::vector<float> sixty = framesAfterASecondAt(Client::Kernel::StepRate::Sixty);

    ASSERT_EQ(sixty.size(), original.size());
    ASSERT_TRUE(std::ranges::any_of(original, [](float advanced) { return advanced != 0.0f; }));
    for (std::size_t index = 0; index < original.size(); ++index)
        EXPECT_NEAR(sixty[index], original[index], 1e-3f) << "object " << index;
}

// At 60 the selection's camera takes the world's time (0x635ae0), and each draw is an original frame: from a game's
// zoom it closes in half a second what the original's ten frames of 46.875 ms close (0x636008).
TEST(CharacterSelectSceneTest, AtSixtyTheCameraZoomsOutInTheOriginalsTime)
{
    const auto zoomAfterHalfASecondAt = [](Client::Kernel::StepRate rate, Client::Core::Duration draw)
    {
        const auto world = std::make_unique<Client::Kernel::WorldState>();
        Client::FrontEnd::SelectionState selection(*world, world->States().guild);
        Client::Models::ClothWorld cloth;
        EXPECT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
        Harness tested(true, false, false, &selection, world.get(), &cloth);
        tested.time = Client::Kernel::StepTime(rate);
        world->LendStepTime(tested.time);
        EXPECT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
        constexpr float GameZoom = 200.0f;
        tested.camera.zoom = GameZoom;
        const Client::Core::Duration start = std::chrono::seconds{10};
        for (Client::Core::Duration clock = draw; clock <= std::chrono::milliseconds{500}; clock += draw)
        {
            auto& canvas = tested.target.BeginFrame(start + clock);
            tested.scene->Render(canvas);
            tested.target.Present();
        }
        EXPECT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
        return GameZoom - tested.camera.zoom;
    };

    const float original =
        zoomAfterHalfASecondAt(Client::Kernel::StepRate::Original, 3 * Client::Kernel::TickCountStep);
    const float sixty = zoomAfterHalfASecondAt(Client::Kernel::StepRate::Sixty,
                                               Client::Kernel::StepLength(Client::Kernel::StepRate::Sixty));

    EXPECT_FLOAT_EQ(original, 100.0f);
    EXPECT_NEAR(sixty, original, 10.0f);
}

TEST(CharacterSelectSceneTest, RavenSparksAgeAfterThePreviewAndTheirSlotsAreReused)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    tested.models.EnableRaven();
    CharacterEntryFields lord{.slot = 4, .classByte = 0x80};
    lord.equipment[1] = 5;
    lord.equipment[12] = 0xa0;
    lord.equipment[4] = 3;

    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({lord}));

    ASSERT_FALSE(tested.scene->Failure());
    const auto particles = world.Particles().All();
    ASSERT_TRUE(particles[0].alive);
    EXPECT_EQ(particles[0].type, Client::Particles::SparkParticle);
    EXPECT_EQ(particles[0].life, 9) << "nace con10 y634315 la mueve en el mismo paso";
    world.Actors()[4].flags78 |= 0x1000;
    for (int step = 0; step < 12; ++step)
    {
        tested.Step();
        ASSERT_FALSE(tested.scene->Failure());
    }
    EXPECT_FALSE(world.Particles().Any());
    const auto reused = world.Particles().Create(
        {Client::Particles::SparkParticle, {}, {}, {}, Client::Particles::RavenSparkSubtype, 1.0f}, 0.0f, cloth.random);
    ASSERT_TRUE(reused.has_value());
    EXPECT_EQ(*reused, 0u);
}

// Q-C293: 0x6342f4 passes the ten helpers through 0x444010 in scene 4, without scene 5's dead rider guard (0x44402a):
// rider 0's Uniria, dead, takes its place and its action, alpha at 1 (with the rider's +0x80 at 0), speed 0.34 and
// the rider's alive byte (0x444ac0), and the selection goes on.
TEST(CharacterSelectSceneTest, ASelectionHelperRunsItsBodyWithoutTheGameGuard)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    tested.models.EnableHelpers();
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    auto& helpers = world.Helpers();
    helpers[0].horse.alpha = 0.5f;
    helpers[1].alive = true;
    helpers[1].type = Client::Tables::Word(Client::Pets::UniriaModel);
    helpers[1].rider = 0;
    ASSERT_FALSE(world.Actors()[0].alive);

    tested.Step();

    ASSERT_FALSE(tested.scene->Failure()) << *tested.scene->Failure();
    EXPECT_FLOAT_EQ(helpers[0].horse.alpha, 0.5f);
    EXPECT_FALSE(helpers[1].alive);
    EXPECT_EQ(helpers[1].horse.alpha, 1.0f);
    EXPECT_EQ(helpers[1].position, world.Actors()[0].position);
    EXPECT_EQ(helpers[1].horse.speed, std::bit_cast<float>(0x3eae147bu));
}

// 0x63486a: 0x4453b0 in scene 4 draws the character's Uniria with the scale at 1 (0x4452f1, not 0x443d70's 0.9) and
// 0x5ffce0's color with the terrain light of the 54, without stopping.
TEST(CharacterSelectSceneTest, TheSelectionDrawsTheUniriaOfItsCharacter)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    tested.models.EnableHelpers();
    // Nothing in the hands and no wings: 0x50ba30's tail draws what hangs, and the test model has no items.
    CharacterEntryFields hero;
    hero.equipment[0] = 0xff;
    hero.equipment[1] = 0xff;
    hero.equipment[4] = 0x0f;
    hero.equipment[11] = 0xf0;
    hero.equipment[12] = 0xf0;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({hero}));
    ASSERT_FALSE(tested.scene->Failure()) << *tested.scene->Failure();
    auto& uniria = world.Helpers()[1];
    uniria.alive = true;
    uniria.type = Client::Tables::Word(Client::Pets::UniriaModel);
    uniria.rider = 0;
    uniria.scale = 0.9f;
    uniria.horse.alpha = 1.0f;
    uniria.position = world.Actors()[0].position;

    static_cast<void>(tested.Frame());

    ASSERT_FALSE(tested.scene->Failure()) << *tested.scene->Failure();
    EXPECT_TRUE(uniria.seen);
    EXPECT_EQ(uniria.scale, 1.0f);
}

// A helper 0x444010 cannot move stops at 0x6342f4 → 0x444083 before the pool, the preview and the particles
// (0x634315): it spends no rand() and does not advance the counter, and the alpha that rose (0x4e9980) stays.
TEST(CharacterSelectSceneTest, ASelectionHelperFailureKeepsItsPrefixBeforeThePool)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    auto& helpers = world.Helpers();
    helpers[0].horse.alpha = 0.5f;
    helpers[1].alive = true;
    helpers[1].type = 0xae;
    helpers[1].rider = 0;
    auto& spark = world.Particles().All()[0];
    spark.alive = true;
    spark.type = Client::Particles::SparkParticle;
    spark.subtype = Client::Particles::RavenSparkSubtype;
    spark.life = 7;
    constexpr std::uint32_t Seed = 16;
    cloth.random = Client::Crt::CrtRandom(Seed);
    cloth.logicSteps = 41;

    tested.Step();

    EXPECT_EQ(cloth.random.State(), Seed);
    EXPECT_EQ(cloth.logicSteps, 41);
    EXPECT_EQ(spark.life, 7);
    EXPECT_FLOAT_EQ(helpers[0].horse.alpha, 0.5f);
    EXPECT_TRUE(helpers[1].alive);
    EXPECT_EQ(helpers[1].horse.alpha, std::bit_cast<float>(0x3dcccccdu));
    ASSERT_TRUE(tested.scene->Failure());
    EXPECT_NE(tested.scene->Failure()->find("0x6342f4 → 0x444083"), std::string::npos) << *tested.scene->Failure();
}

TEST(CharacterSelectSceneTest, AParticleBindingFailureKeepsItsPrefixAndSkipsClothAndLaterSlots)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    auto particles = world.Particles().All();
    for (std::size_t slot = 0; slot < 3; ++slot)
    {
        particles[slot].alive = true;
        particles[slot].type = Client::Particles::SparkParticle;
        particles[slot].subtype = Client::Particles::RavenSparkSubtype;
        particles[slot].life = 5;
    }
    particles[1].type = 0xbeef;
    particles[1].moves = true;
    particles[1].position = {1.0f, 2.0f, 3.0f};
    particles[1].velocity = {4.0f, 0.0f, 0.0f};
    selection.PreviewActor().animation.frame = 0;
    selection.PreviewActor().headTurn = {};
    constexpr std::uint32_t Seed = 16;
    cloth.random = Client::Crt::CrtRandom(Seed);
    cloth.logicSteps = 41;

    tested.Step();

    EXPECT_EQ(particles[0].life, 4);
    EXPECT_EQ(particles[1].life, 4);
    EXPECT_EQ(particles[1].position, (glm::vec3{5.0f, 2.0f, 3.0f}));
    EXPECT_EQ(particles[2].life, 5);
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 23).State());
    EXPECT_EQ(cloth.logicSteps, 41);
    ASSERT_TRUE(tested.scene->Failure());
    EXPECT_NE(tested.scene->Failure()->find("0x634315"), std::string::npos);
}

// 0x634315 calls the game's 0x5446e0: a full set's orbit (0x510339, the 0x60f/0 with the character as owner) reads its
// owner's action (0x547354) in the selection too, and in [0xd, 0x21] it falls.
TEST(CharacterSelectSceneTest, TheSetOrbitReadsItsOwnersActionInTheSelection)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    ASSERT_FALSE(tested.scene->Failure().has_value());
    constexpr std::size_t OwnerSlot = 7;
    constexpr std::uint8_t FallingAction = 0xd;
    auto& owner = world.Actors()[OwnerSlot];
    owner.alive = true;
    owner.type = 0xf1;
    owner.animation.action = FallingAction;
    const float clock = 1000.0f;
    Client::Crt::CrtRandom random(1);
    Client::Particles::PortableParticleTrigonometry trigonometry;
    const auto created = world.Particles().CreateChecked(
        {Client::Particles::OrbitParticle, owner.position, owner.angles, glm::vec3(1.0f), 0,
         std::bit_cast<float>(0x3e428f5cu)},
        std::cref(clock), random, 0, trigonometry,
        Client::Particles::ParticleOwner{Client::Particles::ParticleOwnerKind::Actor, OwnerSlot});
    ASSERT_TRUE(created.HasValue());
    ASSERT_TRUE(created.Value());

    tested.Step();

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    ASSERT_EQ(owner.animation.action, FallingAction);
    EXPECT_EQ(world.Particles().All()[*created.Value()].subtype, 1);
}

// ADR 0009: if 0x5fb570 cannot handle the camera's D (it does not fit in an int64), the frame is cut before the world
// pass, the scene stays in Failure with the address and the globals stay as they were.
TEST(CharacterSelectSceneTest, ATrapezoidErrorCutsTheFrame)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.camera.distance = std::numeric_limits<float>::quiet_NaN();
    tested.states.camera.trapezoidLevel.effectiveLevel = 3;

    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_TRUE(tested.scene->Failure().has_value());
    EXPECT_NE(tested.scene->Failure()->find("0x5fb570"), std::string::npos) << *tested.scene->Failure();
    EXPECT_EQ(std::ranges::find(events, Kind::Models, &FrameEvent::kind), events.end());
    EXPECT_EQ(tested.states.camera.trapezoid.x, (std::array<float, 4>{}));
    EXPECT_EQ(tested.states.camera.trapezoidLevel.effectiveLevel, 3);
    EXPECT_TRUE(tested.Frame().empty()) << "cortada, no vuelve a dibujar";
}

// F3 02 deactivates the view from Poll: without another Step it disappears, but the CPU record stays alive.
TEST(CharacterSelectSceneTest, ADeletedOneDisappearsWhenPollIsFollowedByRenderWithoutStep)
{
    constexpr std::uint8_t DeletedSlot = 1;
    SelectionWithItsWorld with;
    Client::FrontEnd::SelectionState& selection = with.selection;
    Harness tested(true, true, false, &selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare({{DeletedSlot, "char0001"}})));
    ASSERT_FALSE(PartVertices(tested.Frame()).empty());
    const auto retained = selection.Slots()[DeletedSlot];
    tested.online.session.ChooseCharacter(DeletedSlot);
    tested.online.session.DeleteCharacter(Client::Protocol::FrontEnd::DeleteCodeFromText("1234"));
    tested.online.socket.reads = {Client::Tests::Bytes({0xc1, 0x05, 0xf3, 0x02, 0x01})};

    ASSERT_NO_FATAL_FAILURE(tested.Poll());

    ASSERT_EQ(tested.online.session.State(), SessionState::ChoosingCharacter);
    ASSERT_TRUE(tested.online.session.Characters()->characters.empty());
    EXPECT_EQ(selection.Slots()[DeletedSlot].revision, retained.revision);
    EXPECT_EQ(selection.Slots()[DeletedSlot].position, retained.position);
    EXPECT_TRUE(PartVertices(tested.Frame()).empty());
    EXPECT_EQ(selection.Slots()[DeletedSlot].revision, retained.revision);
    EXPECT_EQ(selection.Slots()[DeletedSlot].position, retained.position);
}

// The replies that do not delete: 0 → 0x92, 3 → 0x62 and another → 0x89 (0x4e2fe9). The character stays.
TEST(CharacterSelectSceneTest, ARefusedDeletionShowsItsNotice)
{
    for (const auto& [result, text] : {std::pair{std::uint8_t{0}, std::string_view{"del gremio"}},
                                       std::pair{std::uint8_t{3}, std::string_view{"char bloqueado"}},
                                       std::pair{std::uint8_t{4}, std::string_view{"codigo invalido"}}})
    {
        SelectionWithItsWorld with;
        Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
        ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
        tested.ClickAt(tested.OnScreen(3));
        tested.ClickAt(DeleteButton);
        tested.Tap(Key::Enter);
        tested.Tap(Key::Enter);

        tested.Receive(Client::Tests::Bytes({0xC1, 0x05, 0xF3, 0x02, result}));

        const std::vector<FrameEvent> events = tested.Frame();
        EXPECT_TRUE(Draws(events, text)) << static_cast<int>(result);
        ASSERT_NE(tested.online.session.ChosenCharacter(), nullptr);
        EXPECT_EQ(tested.online.session.ChosenCharacter()->slot, 3);
        // Both stay: six meshes each, with the outline on the 3, the last one under the mouse.
        EXPECT_EQ(PartVertices(events).size(), 2u * 6u * 3u);
        EXPECT_EQ(OutlineVertices(events).size(), 6u * 3u);
    }
}

// Esc in the confirmation or in the code closes without sending anything (0x6436a0).
TEST(CharacterSelectSceneTest, CancellingTheDeletionSendsNothing)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(tested.OnScreen(3));
    tested.ClickAt(DeleteButton);
    ASSERT_TRUE(Draws(tested.Frame(), "borrar char0002"));
    tested.Tap(Key::Escape);
    EXPECT_FALSE(ShowsANotice(tested.Frame()));

    tested.ClickAt(DeleteButton);
    tested.Tap(Key::Enter);
    ASSERT_TRUE(Draws(tested.Frame(), "el codigo"));
    ASSERT_TRUE(tested.scene->WantsTextInput());
    tested.Tap(Key::Escape);

    EXPECT_FALSE(ShowsANotice(tested.Frame()));
    EXPECT_FALSE(tested.scene->WantsTextInput());
    EXPECT_TRUE(tested.DeletesSent().empty());
    EXPECT_EQ(tested.online.session.State(), SessionState::ChoosingCharacter);
}

// The one the session created (F3 01 with 1) appears in its place, with its class's parts and without equipment
// (Q-C103). Poll builds it unseen (0x511290 leaves +0x16c at 0): a draw before the next step leaves it out, and that
// step's 0x508f00 brings it.
TEST(CharacterSelectSceneTest, ACreatedOneAppearsWithTheStepThatSeesIt)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    tested.online.session.CreateCharacter("char0003", 0);
    tested.online.socket.reads = {CreatedBytes(1)};
    ASSERT_NO_FATAL_FAILURE(tested.Poll());
    ASSERT_EQ(tested.online.session.State(), SessionState::ChoosingCharacter);
    EXPECT_TRUE(PartVertices(tested.Frame()).empty());

    tested.Step();

    EXPECT_EQ(PartVertices(tested.Frame()).size(), 5u * 3u);
}

// Two identical F3 01 build twice: the second rebuilds its character even though SameEntry says they are equal.
// 0x511290 starts it over at its action's first key and unseen (+0x16c at 0, 0x511bd8): a draw before the next step
// leaves it out, as with the first. Slot 1 is observed without Hero or the camera explaining the change.
TEST(CharacterSelectSceneTest, AnIdenticalCreationRebuildsItsCharacter)
{
    constexpr int SelectionMap = 54;
    constexpr std::uint8_t CreatedSlot = 1;
    SelectionWithItsWorld with;
    Harness tested(true, true, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    ASSERT_TRUE(with.selection.IsInitialized());
    ASSERT_EQ(Client::Maps::Number(with.selection.Map()), SelectionMap);
    const auto create = [&tested]
    {
        tested.online.session.CreateCharacter("char0003", 1);
        tested.online.socket.reads = {CreatedBytes(CreatedSlot)};
        ASSERT_NO_FATAL_FAILURE(tested.Poll());
        ASSERT_EQ(tested.online.session.State(), SessionState::ChoosingCharacter);
        ASSERT_TRUE(tested.online.session.Characters().has_value());
        ASSERT_EQ(tested.online.session.Characters()->characters.size(), 1u);
        ASSERT_TRUE(tested.online.session.Characters()->characters.front().withoutEquipment);
    };
    const Client::Kernel::ActorState& created = with.world.Actors()[CreatedSlot];
    ASSERT_NO_FATAL_FAILURE(create());
    ASSERT_EQ(with.selection.Slots()[CreatedSlot].revision, 1u);
    const float firstKey = created.animation.frame;
    tested.Step();
    ASSERT_EQ(PartVertices(tested.Frame()).size(), 5u * 3u);
    ASSERT_NE(created.animation.frame, firstKey);

    ASSERT_NO_FATAL_FAILURE(create());

    ASSERT_EQ(with.selection.Slots()[CreatedSlot].revision, 2u);
    EXPECT_EQ(created.animation.frame, firstKey);
    EXPECT_TRUE(PartVertices(tested.Frame()).empty());
}

TEST(CharacterSelectSceneTest, ADuplicatedSlotDrawsOnlyItsLastEntryAcrossRepeatedSyncs)
{
    const CharacterEntryFields first{.slot = 0, .name = "char0001"};
    const CharacterEntryFields last{.slot = 0, .name = "char0002", .classByte = 0x40};
    Harness duplicated;
    Harness single;
    ASSERT_NO_FATAL_FAILURE(duplicated.ReachTheChoiceWith({first, last}));
    ASSERT_NO_FATAL_FAILURE(single.ReachTheChoiceWith({last}));
    for (int frame = 0; frame < 2; ++frame)
    {
        const auto twice = duplicated.Frame();
        const auto once = single.Frame();
        const auto actual = std::ranges::find(twice, Kind::Models, &FrameEvent::kind);
        const auto expected = std::ranges::find(once, Kind::Models, &FrameEvent::kind);
        ASSERT_NE(actual, twice.end());
        ASSERT_NE(expected, once.end());
        ASSERT_EQ(actual->modelVertices.size(), expected->modelVertices.size());
        for (std::size_t vertex = 0; vertex < actual->modelVertices.size(); ++vertex)
        {
            EXPECT_EQ(actual->modelVertices[vertex].position, expected->modelVertices[vertex].position);
        }
    }
}

TEST(CharacterSelectSceneTest, ACreatedOneAppearsInItsSlot)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    tested.online.session.CreateCharacter("char0003", 1);

    tested.Receive(CreatedBytes(1));

    const std::vector<Client::Render::ModelVertex> parts = PartVertices(tested.Frame());
    // The class's five parts, without the head (which goes only with the 0x1012 helmets and others), one triangle each.
    ASSERT_EQ(parts.size(), 2u * 6u * 3u + 5u * 3u);
    const bool inSlotOne =
        std::ranges::any_of(parts,
                            [](const Client::Render::ModelVertex& vertex)
                            {
                                return std::abs(vertex.position.x - CharacterSlots[1].position.x) < 1e-3f &&
                                       std::abs(vertex.position.y - CharacterSlots[1].position.y) < 1e-3f;
                            });
    EXPECT_TRUE(inSlotOne);
    // Once: the line belongs to the change, not to each step.
    tested.Step();
    EXPECT_EQ(std::ranges::count_if(tested.sink.lines, [](const std::string& line)
                                    { return line.find("la selección tiene ahora") != std::string::npos; }),
              1);
    EXPECT_EQ(std::ranges::count_if(tested.sink.lines, [](const std::string& line)
                                    { return line.find("la selección tiene 2 personajes") != std::string::npos; }),
              1);
}
// The session ends with the F3 02 reply and the GS close in the same read: the failure's 0x70 notice stays on top
// and its OK closes the game; the reply does not cover it.
TEST(CharacterSelectSceneTest, AResultThatComesWithTheCloseLeavesTheFailureNotice)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(tested.OnScreen(3));
    tested.ClickAt(DeleteButton);
    tested.Tap(Key::Enter);
    tested.Tap(Key::Enter);
    ASSERT_EQ(tested.online.session.State(), SessionState::WaitingDeleteResult);

    tested.online.socket.reads = {Client::Tests::Bytes({0xC1, 0x05, 0xF3, 0x02, 0x04})};
    tested.online.socket.peerClosed = true;
    tested.Step();

    ASSERT_EQ(tested.online.session.State(), SessionState::Failed);
    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_TRUE(Draws(events, "no conecta"));
    EXPECT_FALSE(Draws(events, "codigo invalido"));
    tested.Tap(Key::Enter);
    EXPECT_TRUE(tested.scene->WantsToQuit());
}

// A notice that opens in a step is handled from the next one: an Enter of that step does not close it before it is
// seen.
TEST(CharacterSelectSceneTest, TheResultNoticeIsSeenEvenWithAnEnterInItsStep)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(tested.OnScreen(3));
    tested.ClickAt(DeleteButton);
    tested.Tap(Key::Enter);
    tested.Tap(Key::Enter);

    tested.online.socket.reads = {Client::Tests::Bytes({0xC1, 0x05, 0xF3, 0x02, 0x04})};
    tested.Tap(Key::Enter);

    EXPECT_TRUE(Draws(tested.Frame(), "codigo invalido"));
}

// 0x511290 leaves a new character without a guild (+0x368 at 0xff): the one created in the session can be deleted,
// with the confirmation.
TEST(CharacterSelectSceneTest, ACreatedOneCanBeDeleted)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.online.session.CreateCharacter("char0003", 1);
    tested.Receive(CreatedBytes(1));
    tested.ClickAt(tested.OnScreen(1));
    ASSERT_NE(tested.online.session.ChosenCharacter(), nullptr);
    ASSERT_EQ(tested.online.session.ChosenCharacter()->slot, 1);

    tested.ClickAt(DeleteButton);

    EXPECT_TRUE(Draws(tested.Frame(), "borrar char0003"));
}

// Those still in the list keep their animation when another enters: slot 0's wings stay where they were going, as in
// a selection where nothing happened.
TEST(CharacterSelectSceneTest, TheOthersKeepTheirAnimation)
{
    const auto wingZ = [](Harness& tested)
    {
        const std::vector<Client::Render::ModelVertex> wings = WingVertices(tested.Frame());
        EXPECT_FALSE(wings.empty());
        return wings.empty() ? 0.0f : wings.front().position.z;
    };
    SelectionWithItsWorld quietWorld;
    Harness quiet(true, true, false, &quietWorld.selection, &quietWorld.world, &quietWorld.cloth);
    ASSERT_NO_FATAL_FAILURE(quiet.ReachTheChoiceWith(TwoWingedCharacters()));
    SelectionWithItsWorld busyWorld;
    Harness busy(true, true, false, &busyWorld.selection, &busyWorld.world, &busyWorld.cloth);
    ASSERT_NO_FATAL_FAILURE(busy.ReachTheChoiceWith(TwoWingedCharacters()));
    const auto later = [](Harness& tested) { tested.online.clock.Advance(std::chrono::milliseconds{40}); };
    for (int step = 0; step < 5; ++step)
    {
        for (Harness* tested : {&quiet, &busy})
        {
            later(*tested);
            tested->Step();
            static_cast<void>(tested->Frame());
        }
    }

    later(quiet);
    quiet.Step();
    busy.online.session.CreateCharacter("char0003", 1);
    later(busy);
    busy.Receive(CreatedBytes(1));

    EXPECT_FLOAT_EQ(wingZ(busy), wingZ(quiet));
}

// The one created in an occupied place overwrites it (Q-C103): it comes out with its class's parts, without
// equipment.
TEST(CharacterSelectSceneTest, ACreatedOneReplacesTheOneInItsSlot)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    tested.online.session.CreateCharacter("char0003", 1);

    tested.Receive(CreatedBytes(3));

    EXPECT_EQ(PartVertices(tested.Frame()).size(), 6u * 3u + 5u * 3u);
}

// With a notice open, the bar's buttons do not have the mouse (0x65fc30 gives it to the notice): delete, just
// pressed, returns to its normal frame under the confirmation.
TEST(CharacterSelectSceneTest, TheBarLetsGoOfTheMouseUnderANotice)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(tested.OnScreen(3));
    tested.ClickAt(DeleteButton);
    tested.Step();

    const std::vector<FrameEvent> events = tested.Frame();
    const auto remove = std::ranges::find(events, std::optional<TextureSlot>{TextureSlot{0x12}}, &FrameEvent::texture);
    ASSERT_NE(remove, events.end());
    EXPECT_FLOAT_EQ(std::ranges::min(remove->vertices, {}, &Client::Render::SpriteVertex::v).v,
                    std::ranges::min(ConnectQuad(events).vertices, {}, &Client::Render::SpriteVertex::v).v);
}

// With the mouse over the bar, the outline stays on the last one (0x59ec80 does not run).
TEST(CharacterSelectSceneTest, OverTheBarTheOutlineStaysWhereItWas)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    const glm::vec2 point = tested.OnScreen(3);
    Client::Tests::MoveMouse(tested.input, static_cast<int>(point.x), static_cast<int>(point.y));
    tested.Step();

    Client::Tests::MoveMouse(tested.input, 300, 420);
    tested.Step();

    EXPECT_EQ(OutlineVertices(tested.Frame()).size(), 6u * 3u);
    Client::Tests::MoveMouse(tested.input, 300, 390);
    tested.Step();
    EXPECT_TRUE(OutlineVertices(tested.Frame()).empty());
}
// If the frame has the create window: the name's background, cha_id (0xc).
bool ShowsTheCreateWindow(const std::vector<FrameEvent>& events)
{
    return std::ranges::any_of(events, [](const FrameEvent& event)
                               { return event.texture == std::optional<TextureSlot>{TextureSlot{0xc}}; });
}

// The bar's create button opens the window (0x65f690(+0x8498)), above the bar and with the name field, which has the
// keyboard.
TEST(CharacterSelectSceneTest, TheCreateButtonOpensTheWindow)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    EXPECT_FALSE(ShowsTheCreateWindow(tested.Frame()));

    tested.ClickAt(CreateButton);

    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_TRUE(ShowsTheCreateWindow(events));
    EXPECT_TRUE(tested.scene->WantsTextInput());
    const auto bar = std::ranges::find(events, std::optional<TextureSlot>{TextureSlot{0xe}}, &FrameEvent::texture);
    const auto window = std::ranges::find(events, std::optional<TextureSlot>{TextureSlot{0xc}}, &FrameEvent::texture);
    EXPECT_LT(bar, window);
}

// 0x63d990 with a name that passes: the F3 01 with the name and the class (the Dark Knight, marked even though pkt[4]
// at 0 leaves it disabled), the window closes and the 0x5d opens. With 1, the 0x5d closes and the new one enters.
TEST(CharacterSelectSceneTest, ACreationSendsF301AndTheNewOneEnters)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    tested.ClickAt(CreateButton);
    tested.Type("char0003");

    tested.Tap(Key::Enter);

    EXPECT_EQ(tested.online.session.State(), SessionState::WaitingCreateResult);
    const std::vector<Client::Network::Packet> creates = tested.CharacterPacketsSent(0x01);
    ASSERT_EQ(creates.size(), 1u);
    const auto expected = Client::Protocol::FrontEnd::WriteCharacterCreate(Client::Tests::NameBytes("char0003"), 1);
    EXPECT_TRUE(Client::Tests::SameBytes(creates[0].Bytes(), Client::Network::Xor32Decode(expected.packet).Bytes()));
    std::vector<FrameEvent> events = tested.Frame();
    EXPECT_FALSE(ShowsTheCreateWindow(events));
    EXPECT_TRUE(Draws(events, "espere"));
    EXPECT_FALSE(tested.scene->WantsTextInput());

    tested.Receive(CreatedBytes(1));

    events = tested.Frame();
    EXPECT_FALSE(ShowsANotice(events));
    EXPECT_EQ(PartVertices(events).size(), 2u * 6u * 3u + 5u * 3u);
}

// The name checks (0x63d990): a short one gives the 0x79 and one with a FilterName.bmd word the 0x72, above the
// window, which keeps the name; the notice's OK returns to it, and nothing is sent.
TEST(CharacterSelectSceneTest, ARefusedNameKeepsTheWindow)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(CreateButton);
    tested.Type("abc");
    tested.Tap(Key::Enter);
    std::vector<FrameEvent> events = tested.Frame();
    EXPECT_TRUE(Draws(events, "corto"));
    EXPECT_TRUE(ShowsTheCreateWindow(events));

    tested.Tap(Key::Enter);
    events = tested.Frame();
    EXPECT_FALSE(ShowsANotice(events));
    EXPECT_TRUE(Draws(events, "abc"));
    tested.Type("GMx");
    tested.Tap(Key::Enter);
    EXPECT_TRUE(Draws(tested.Frame(), "filtrado"));

    EXPECT_TRUE(tested.CharacterPacketsSent(0x01).empty());
    EXPECT_EQ(tested.online.session.State(), SessionState::ChoosingCharacter);
}

// 457 (without the real one's space, which is forbidden by itself) forbids its record's bytes, which the typed name
// has, not the text's UTF-8.
TEST(CharacterSelectSceneTest, ANameWithText457IsRefused)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(CreateButton);
    tested.Type("Operación");
    tested.Tap(Key::Enter);

    EXPECT_TRUE(Draws(tested.Frame(), "filtrado"));
    EXPECT_TRUE(tested.CharacterPacketsSent(0x01).empty());
}

// With 0 or 2, the window opens again, empty, with the 0x36 or the 0x37 on top (0x4c2290).
TEST(CharacterSelectSceneTest, ARefusedCreationReopensTheWindow)
{
    for (const auto& [result, text] : {std::pair{std::uint8_t{0}, std::string_view{"rechazado"}},
                                       std::pair{std::uint8_t{2}, std::string_view{"limite"}}})
    {
        Harness tested;
        ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
        tested.ClickAt(CreateButton);
        tested.Type("char0003");
        tested.Tap(Key::Enter);

        tested.Receive(Client::Tests::Bytes({0xC1, 0x05, 0xF3, 0x01, result}));

        std::vector<FrameEvent> events = tested.Frame();
        EXPECT_TRUE(Draws(events, text)) << static_cast<int>(result);
        EXPECT_TRUE(ShowsTheCreateWindow(events));
        EXPECT_FALSE(Draws(events, "char0003"));
        tested.Tap(Key::Enter);
        events = tested.Frame();
        EXPECT_FALSE(ShowsANotice(events));
        EXPECT_TRUE(ShowsTheCreateWindow(events));
    }
}

// 0x63d7c0 with pkt[4]: with 2, class 2 can be picked and 4 cannot; the F3 01 carries the chosen one.
TEST(CharacterSelectSceneTest, TheClassesFollowTheList)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWithClasses(2));
    tested.ClickAt(CreateButton);
    const Client::FrontEnd::CreateWindowLayout layout = Client::FrontEnd::LayoutCreateWindow(PixelSize{640, 480}, 2);
    tested.ClickAt({static_cast<float>(layout.classes[2].x + 5), static_cast<float>(layout.classes[2].y + 5)});
    tested.ClickAt({static_cast<float>(layout.classes[4].x + 5), static_cast<float>(layout.classes[4].y + 5)});
    tested.Type("char0003");

    tested.Tap(Key::Enter);

    const std::vector<Client::Network::Packet> creates = tested.CharacterPacketsSent(0x01);
    ASSERT_EQ(creates.size(), 1u);
    EXPECT_EQ(creates[0].Bytes().back(), std::byte{0x20});
}

// With a name notice on top, the window's buttons let go of the mouse: the window's OK, with the mouse over it when
// Enter was pressed, returns to its normal frame, like the notice's OK.
TEST(CharacterSelectSceneTest, UnderANoticeTheWindowLetsGoOfTheMouse)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(CreateButton);
    const Client::FrontEnd::CreateWindowLayout layout = Client::FrontEnd::LayoutCreateWindow(PixelSize{640, 480}, 1);
    Client::Tests::MoveMouse(tested.input, layout.ok.x + 5, layout.ok.y + 5);
    tested.Step();
    tested.Tap(Key::Enter);
    tested.Step();

    std::vector<float> tops;
    for (const FrameEvent& event : tested.Frame())
    {
        if (event.texture == std::optional<TextureSlot>{TextureSlot{0x724}})
        {
            tops.push_back(std::ranges::min(event.vertices, {}, &Client::Render::SpriteVertex::v).v);
        }
    }
    ASSERT_EQ(tops.size(), 2u);
    EXPECT_FLOAT_EQ(tops[0], tops[1]);
}

// With the window open, Esc closes it and Enter is its own: it does not enter the world with the chosen one.
TEST(CharacterSelectSceneTest, TheWindowTakesEnterAndEsc)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(tested.OnScreen(3));
    tested.ClickAt(CreateButton);

    tested.Tap(Key::Enter);
    EXPECT_EQ(tested.scene->Next(), std::nullopt);
    EXPECT_TRUE(Draws(tested.Frame(), "corto"));
    tested.Tap(Key::Enter);
    tested.Tap(Key::Escape);

    EXPECT_FALSE(ShowsTheCreateWindow(tested.Frame()));
    EXPECT_FALSE(tested.scene->WantsTextInput());
    EXPECT_EQ(tested.scene->Next(), std::nullopt);
}
// The F3 01 reply with 0 and the GS close in the same read: the failure's 0x70 stays, and the window does not open
// again over a fallen session.
TEST(CharacterSelectSceneTest, ACreationResultWithTheCloseLeavesTheFailureNotice)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(CreateButton);
    tested.Type("char0003");
    tested.Tap(Key::Enter);
    ASSERT_EQ(tested.online.session.State(), SessionState::WaitingCreateResult);

    tested.online.socket.reads = {Client::Tests::Bytes({0xC1, 0x05, 0xF3, 0x01, 0x00})};
    tested.online.socket.peerClosed = true;
    tested.Step();

    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_TRUE(Draws(events, "no conecta"));
    EXPECT_FALSE(Draws(events, "rechazado"));
    EXPECT_FALSE(ShowsTheCreateWindow(events));
    tested.Tap(Key::Enter);
    EXPECT_TRUE(tested.scene->WantsToQuit());
}

// The F3 01 reply's notice is handled from the next step: an Enter of the step it arrives in does not close it
// before it is seen.
TEST(CharacterSelectSceneTest, TheCreationNoticeIsSeenEvenWithAnEnterInItsStep)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(CreateButton);
    tested.Type("char0003");
    tested.Tap(Key::Enter);

    tested.online.socket.reads = {Client::Tests::Bytes({0xC1, 0x05, 0xF3, 0x01, 0x00})};
    tested.Tap(Key::Enter);

    EXPECT_TRUE(Draws(tested.Frame(), "rechazado"));
}

// Both lists go to their place: a name that starts with '/' skips Filter.bmd, not FilterName.bmd.
TEST(CharacterSelectSceneTest, ASlashNameStillMeetsFilterName)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(CreateButton);
    tested.Type("/GMxx");

    tested.Tap(Key::Enter);

    EXPECT_TRUE(Draws(tested.Frame(), "filtrado"));
    EXPECT_TRUE(tested.CharacterPacketsSent(0x01).empty());
}

// Q-C118: with a longer try before, 0x447ca0 sees its leftovers in the buffer: "abcde" after "abcdef g" gives the
// 0x7a. And with a notice on top, what is typed still goes to the name.
TEST(CharacterSelectSceneTest, TheBufferOfAnEarlierTryCounts)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(CreateButton);
    tested.Type("abcdef g");
    tested.Tap(Key::Enter);
    ASSERT_TRUE(Draws(tested.Frame(), "filtrado"));
    tested.Type("\b\b\b");
    tested.Tap(Key::Enter);
    ASSERT_FALSE(ShowsANotice(tested.Frame()));
    ASSERT_TRUE(Draws(tested.Frame(), "abcde"));

    tested.Tap(Key::Enter);

    EXPECT_TRUE(Draws(tested.Frame(), "simbolos"));
    EXPECT_TRUE(tested.CharacterPacketsSent(0x01).empty());
}

TEST(CharacterSelectSceneTest, TheNameIsNotLogged)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(CreateButton);
    tested.Type("xGMx");
    tested.Tap(Key::Enter);
    tested.Tap(Key::Enter);
    tested.Type("\b\b\b\bchar0009");
    tested.Tap(Key::Enter);
    ASSERT_EQ(tested.online.session.State(), SessionState::WaitingCreateResult);

    for (const std::vector<std::string>* lines : {&tested.sink.lines, &tested.online.sink.lines})
    {
        for (const std::string& line : *lines)
        {
            EXPECT_EQ(line.find("xGMx"), std::string::npos) << line;
            EXPECT_EQ(line.find("char0009"), std::string::npos) << line;
        }
    }
}
// A NewFace of class `characterClass` in Logo\ (the tests' model, with the chasellight texture, which the
// selection's set already wrote) for the preview.
void WriteNewFace(const Harness& tested, int characterClass)
{
    Client::Data::Models::Model face = Client::Tests::SampleModel();
    face.meshes[0].textureName = "chasellight.jpg";
    // All vertices at the root: the mesh moves whole, and its edges only change with the object's scale.
    for (auto& vertex : face.meshes[0].vertices)
    {
        vertex.bone = 0;
    }
    Client::Tests::WriteSceneFile(tested.folder.Path(), "Logo/NewFace0" + std::to_string(characterClass + 1) + ".bmd",
                                  Client::Tests::EncryptedBmd(Client::Tests::BmdContent(face)));
}

std::vector<FrameEvent> ModelPasses(const std::vector<FrameEvent>& events)
{
    std::vector<FrameEvent> passes;
    std::ranges::copy_if(events, std::back_inserter(passes),
                         [](const FrameEvent& event) { return event.kind == Kind::Models; });
    return passes;
}

// 0x63e460: with the window open, after its base, its own 3D pass with the 410 × 335 viewport from the box and the
// preview's camera, with the chosen class's NewFace; then, the rest of the window.
TEST(CharacterSelectSceneTest, TheWindowDrawsThePreviewInItsOwnPass)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(tested, 1));
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    EXPECT_EQ(ModelPasses(tested.Frame()).size(), 1u);

    tested.ClickAt(CreateButton);

    const std::vector<FrameEvent> events = tested.Frame();
    const std::vector<FrameEvent> passes = ModelPasses(events);
    ASSERT_EQ(passes.size(), 2u);
    const Client::Render::Pass3D expected = Client::Render::MakePass3D(
        PixelSize{640, 480},
        Client::FrontEnd::PreviewViewport(Client::FrontEnd::LayoutCreateWindow(PixelSize{640, 480}, 1).box,
                                          PixelSize{640, 480}),
        Client::FrontEnd::PreviewCamera());
    ASSERT_TRUE(passes[1].pass.has_value());
    EXPECT_EQ(passes[1].pass->viewport, expected.viewport);
    EXPECT_EQ(passes[1].pass->view, expected.view);
    EXPECT_FALSE(passes[1].modelVertices.empty());
    const auto preview = std::ranges::find_if(
        events, [](const FrameEvent& event)
        { return event.kind == Kind::Models && !event.modelVertices.empty() && event.pass->viewport.z == 410; });
    const auto back = std::ranges::find(events, std::optional<TextureSlot>{TextureSlot{0xc}}, &FrameEvent::texture);
    // The base: the full-screen black, untextured (0x669c70(W, H, −1, 0)).
    const auto base = std::ranges::find_if(events,
                                           [](const FrameEvent& event)
                                           {
                                               return event.kind == Kind::Quad && !event.texture &&
                                                      std::abs(event.vertices[0].color.alpha - 128.0f / 255.0f) < 1e-3f;
                                           });
    ASSERT_NE(preview, events.end());
    ASSERT_NE(base, events.end());
    EXPECT_LT(base, preview);
    EXPECT_LT(preview, back);
}

// On 1,920 × 1,080 (ADR 0031): the pass spans the screen's width over the 4:3 rows, the windows lie on the scene canvas
// and read the mouse there, so the bar's buttons reach the screen's edges, as in the original, the create window stays
// in the middle (240 to 1,680) and its preview takes its viewport through that canvas, under a darkening of the whole
// screen.
TEST(CharacterSelectSceneTest, AWideScreenAnchorsTheBarAndThePreview)
{
    constexpr PixelSize Wide{1920, 1080};
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(tested, 1));
    tested.target.SetScreen(Wide);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(Wide);
    // The windows grow with the letters: laid out on the scene's 1,365 × 768 and drawn 1.40625 times larger.
    const Client::Render::CanvasTransform windows = layout.Grown(Client::Render::Canvas::Scene);

    const std::vector<FrameEvent> chosen = tested.Frame();
    const std::vector<FrameEvent> scene = ModelPasses(chosen);
    ASSERT_EQ(scene.size(), 1u);
    EXPECT_EQ(scene[0].pass->viewport, layout.SceneViewport({0, 25, 640, 430}));
    const auto create = std::ranges::find(chosen, std::optional<TextureSlot>{TextureSlot{0xf}}, &FrameEvent::texture);
    ASSERT_NE(create, chosen.end());
    EXPECT_LT(std::ranges::min(create->vertices, {}, &Client::Render::SpriteVertex::x).x, 240.0f);

    // The new UI lays its buttons out in pixels of its screen, the canvas's area, drawn magnified.
    const Client::Ui::Rect button = Client::FrontEnd::LayoutSelectionBar(windows.area).create;
    tested.ClickAt(
        {static_cast<float>(windows.offsetX) + static_cast<float>(button.x + button.width / 2) * windows.magnification,
         static_cast<float>(windows.offsetY) +
             static_cast<float>(button.y + button.height / 2) * windows.magnification});

    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_TRUE(ShowsTheCreateWindow(events));
    const auto window = std::ranges::find(events, std::optional<TextureSlot>{TextureSlot{0xc}}, &FrameEvent::texture);
    ASSERT_NE(window, events.end());
    EXPECT_GE(std::ranges::min(window->vertices, {}, &Client::Render::SpriteVertex::x).x, 240.0f);
    EXPECT_LE(std::ranges::max(window->vertices, {}, &Client::Render::SpriteVertex::x).x, 1680.0f);
    const std::vector<FrameEvent> passes = ModelPasses(events);
    ASSERT_EQ(passes.size(), 2u);
    EXPECT_EQ(
        passes[1].pass->viewport,
        layout.PanelViewport(windows, Client::FrontEnd::PreviewViewport(
                                          Client::FrontEnd::LayoutCreateWindow(windows.area, 1).box, windows.area)));
    const auto base = std::ranges::find_if(events,
                                           [](const FrameEvent& event)
                                           {
                                               return event.kind == Kind::Quad && !event.texture &&
                                                      std::abs(event.vertices[0].color.alpha - 128.0f / 255.0f) < 1e-3f;
                                           });
    ASSERT_NE(base, events.end());
    EXPECT_EQ(std::ranges::min(base->vertices, {}, &Client::Render::SpriteVertex::x).x, 0.0f);
    EXPECT_EQ(std::ranges::max(base->vertices, {}, &Client::Render::SpriteVertex::x).x, 1920.0f);
}

// The preview follows the window's class (0x63d7c0 → 0x63e3e0), with its scale: the Elf's is 9.1 and the Dark
// Knight's 6.05, in the same pose (action 1 from the start).
TEST(CharacterSelectSceneTest, ThePreviewFollowsTheClass)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(tested, 1));
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(tested, 2));
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWithClasses(2));
    tested.ClickAt(CreateButton);
    // The first edge's length: it does not change with the turn, only with the scale.
    const auto spread = [](const FrameEvent& pass)
    { return glm::length(pass.modelVertices[1].position - pass.modelVertices[0].position); };
    const std::vector<FrameEvent> knight = ModelPasses(tested.Frame());
    ASSERT_EQ(knight.size(), 2u);
    ASSERT_FALSE(knight[1].modelVertices.empty());
    const float knightSpread = spread(knight[1]);

    const Client::FrontEnd::CreateWindowLayout layout = Client::FrontEnd::LayoutCreateWindow(PixelSize{640, 480}, 2);
    tested.ClickAt({static_cast<float>(layout.classes[2].x + 5), static_cast<float>(layout.classes[2].y + 5)});

    const std::vector<FrameEvent> elf = ModelPasses(tested.Frame());
    ASSERT_EQ(elf.size(), 2u);
    ASSERT_FALSE(elf[1].modelVertices.empty());
    EXPECT_NEAR(spread(elf[1]) / knightSpread, 9.1f / 6.05f, 1e-3f);
}

// Leave also releases the preview's slots (0x61cc50, from 0x6f8).
TEST(CharacterSelectSceneTest, LeaveReleasesThePreviewSlots)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(tested, 1));
    ASSERT_NO_FATAL_FAILURE(tested.Enter());

    tested.scene->Leave();

    EXPECT_NE(std::ranges::find(tested.store.released, std::uint16_t{0x6f8}), tested.store.released.end());
}

// With a notice on top the preview does not advance: its steps leave it still.
TEST(CharacterSelectSceneTest, UnderANoticeThePreviewStaysStill)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(tested, 1));
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.ClickAt(CreateButton);
    tested.Step();
    const std::vector<FrameEvent> moving = ModelPasses(tested.Frame());
    tested.Step();
    const std::vector<FrameEvent> moved = ModelPasses(tested.Frame());
    ASSERT_EQ(moving.size(), 2u);
    ASSERT_EQ(moved.size(), 2u);
    ASSERT_FALSE(moving[1].modelVertices.empty());
    EXPECT_NE(moving[1].modelVertices[0].position, moved[1].modelVertices[0].position);
    tested.Type("abc");
    tested.Tap(Key::Enter);
    ASSERT_TRUE(Draws(tested.Frame(), "corto"));
    tested.Step();

    const std::vector<FrameEvent> early = ModelPasses(tested.Frame());
    tested.Step();
    const std::vector<FrameEvent> late = ModelPasses(tested.Frame());

    ASSERT_EQ(early.size(), 2u);
    ASSERT_EQ(late.size(), 2u);
    ASSERT_EQ(early[1].modelVertices.size(), late[1].modelVertices.size());
    for (std::size_t i = 0; i < early[1].modelVertices.size(); ++i)
    {
        EXPECT_EQ(early[1].modelVertices[i].position, late[1].modelVertices[i].position) << i;
    }
}

// The preview greets from the entry (0x633f20 → … → 0x63e3e0 with the Dark Knight): in the step that opens the
// window, the same pose as picking another class and going back to the Dark Knight, which rebuild it with action 1
// and advance it. The bar's click opens it and 0x65fc30 handles it in the same step, because the bar goes before in
// the list's copy: it already advances once.
TEST(CharacterSelectSceneTest, ThePreviewGreetsFromTheStart)
{
    const auto firstVertex = [](Harness& tested)
    {
        const std::vector<FrameEvent> passes = ModelPasses(tested.Frame());
        EXPECT_EQ(passes.size(), 2u);
        return passes.size() == 2 && !passes[1].modelVertices.empty() ? passes[1].modelVertices[0].position
                                                                      : glm::vec3(0.0f);
    };
    const Client::FrontEnd::CreateWindowLayout layout = Client::FrontEnd::LayoutCreateWindow(PixelSize{640, 480}, 1);
    Harness opened;
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(opened, 0));
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(opened, 1));
    ASSERT_NO_FATAL_FAILURE(opened.ReachTheChoiceWithClasses(1));
    opened.ClickAt(CreateButton);
    Harness rechosen;
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(rechosen, 0));
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(rechosen, 1));
    ASSERT_NO_FATAL_FAILURE(rechosen.ReachTheChoiceWithClasses(1));
    rechosen.ClickAt(CreateButton);
    rechosen.ClickAt({static_cast<float>(layout.classes[0].x + 5), static_cast<float>(layout.classes[0].y + 5)});
    rechosen.ClickAt({static_cast<float>(layout.classes[1].x + 5), static_cast<float>(layout.classes[1].y + 5)});

    EXPECT_EQ(firstVertex(opened), firstVertex(rechosen));
}
} // namespace

namespace
{
TEST(CharacterSelectSceneTest, SelectionPosesUseTheSharedWorldCarryOnEachFrame)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, true, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(TwoWingedCharacters()));
    static_cast<void>(tested.Frame());
    ASSERT_TRUE(world.PoseCarry().models.contains(std::uint16_t{0x1a12}));
    ASSERT_FALSE(world.PoseCarry().bones.empty());
    const glm::vec3 posed = world.PoseCarry().bones[0][3];
    world.PoseCarry().bones[0][3] = {7, 8, 9};
    static_cast<void>(tested.Frame());
    EXPECT_EQ(world.PoseCarry().bones[0][3], posed);
    EXPECT_EQ(tested.scene->Failure(), std::nullopt);
}

// F1/02 and F3/00 can be dispatched in the same Poll, before scene 4's Enter.
// The new list already built the actors: Enter must not wait for another reply.
TEST(CharacterSelectSceneTest, AListReceivedBeforeSceneEntryDoesNotLeaveTheLastFrameHeld)
{
    auto world = std::make_unique<Client::Kernel::WorldState>();
    Client::FrontEnd::SelectionState selection(*world, world->States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, world.get(), &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.online.LogIn());
    selection.BeginSelection();
    tested.online.session.RequestCharacterList();
    auto characters = TwoCharacters();
    for (auto& character : characters)
        character.equipment[4] = 3; // No pet: FlatModels does not lend Helper01.bmd.
    tested.online.ReceiveTheList(characters);
    ASSERT_NO_FATAL_FAILURE(tested.Poll());
    ASSERT_TRUE(selection.HasReceivedList());
    const auto revision = world->Actors()[3].revision;

    ASSERT_TRUE(tested.scene->Enter().HasValue());
    tested.Step();

    EXPECT_EQ(tested.scene->Failure(), std::nullopt);
    EXPECT_TRUE(selection.HasReceivedList());
    EXPECT_TRUE(selection.IsInitialized());
    EXPECT_FALSE(tested.scene->HoldsTheLastFrame());
    EXPECT_EQ(world->Actors()[3].revision, revision);
    EXPECT_EQ(tested.CharacterPacketsSent(0x00).size(), 1u);
}

// Q-C410: the list (0x4c20a0) builds each character with 0x517270 → 0x511290, which sets its +0x11c to 1 (0x511bf7)
// and gives it its bone buffer (+0x120); 0x6001b0 poses the body there (0x600259). The body reaches the global buffer
// (0x68b181c), and each frame stores it again in its own. The wings, which hang, do go to the global one.
TEST(CharacterSelectSceneTest, TheBodyGoesToItsOwnBonesAndNeverToTheGlobalPose)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, true, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(TwoWingedCharacters()));
    constexpr std::array<std::size_t, 2> Slots{0, 3};
    for (const std::size_t slot : Slots)
    {
        ASSERT_TRUE(world.Actors()[slot].seen);
        world.Actors()[slot].bodyPose.clear();
    }

    static_cast<void>(tested.Frame());

    EXPECT_FALSE(world.PoseCarry().models.contains(Client::Tables::Word(Client::Tables::PlayerSkeletonModel)));
    EXPECT_TRUE(world.PoseCarry().models.contains(std::uint16_t{0x1a12}));
    // Q-C412: the last one of the list leaves its scale and its position in Player.bmd's shared model.
    EXPECT_EQ(world.PlayerModel().scale, world.Actors()[3].scale);
    EXPECT_EQ(world.PlayerModel().origin, world.Actors()[3].position);
    for (const std::size_t slot : Slots)
    {
        SCOPED_TRACE(slot);
        ASSERT_EQ(world.Actors()[slot].bodyPose.size(), 48u);
        world.Actors()[slot].bodyPose[0][3] = {7, 8, 9};
    }

    static_cast<void>(tested.Frame());

    EXPECT_FALSE(world.PoseCarry().models.contains(Client::Tables::Word(Client::Tables::PlayerSkeletonModel)));
    for (const std::size_t slot : Slots)
        EXPECT_NE(world.Actors()[slot].bodyPose[0][3], glm::vec3(7, 8, 9));
    EXPECT_EQ(tested.scene->Failure(), std::nullopt);
}

// 0x50bc05..0x50bcec in the selection (0x634851 → 0x510d00 → 0x50ba30, with world 54): the shadow of each list
// character copies its scale and position to the shared 0x20b (0x60cf70), in list order: the last one's stays. With
// alpha below 0.5 (0x50bc05) it has no shadow and does not copy it.
TEST(CharacterSelectSceneTest, TheShadowsOfTheListPlaceTheSharedShadowModel)
{
    using Client::Models::OriginalFrameTime;
    constexpr Client::Tables::ModelSlot Shadow = Client::Tables::PlayerShadowModel;
    auto world = std::make_unique<Client::Kernel::WorldState>();
    Client::FrontEnd::SelectionState selection(*world, world->States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, true, false, &selection, world.get(), &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(TwoWingedCharacters()));
    ASSERT_EQ(Client::Maps::Number(world->CurrentMap()), 54);
    const auto drawAt = [&tested](Client::Core::Duration clock)
    {
        auto& canvas = tested.target.BeginFrame(clock);
        tested.scene->Render(canvas);
        tested.target.Present();
        EXPECT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    };

    drawAt(OriginalFrameTime);

    // Slot 3 is the last of the list; its tail (DrawCharacterTail) left it scene 4's light of what hangs.
    EXPECT_EQ(world->Actors()[3].drawnLight, glm::vec3(0.4f));
    EXPECT_EQ(world->ModelPlacement(Shadow).origin, world->Actors()[3].position);
    EXPECT_EQ(world->ModelPlacement(Shadow).scale, world->Actors()[3].scale);

    world->PlaceModel(Shadow, {});
    drawAt(OriginalFrameTime);
    EXPECT_EQ(world->ModelPlacement(Shadow).origin, world->Actors()[3].position);

    world->Actors()[3].alpha = 0.4f;
    drawAt(OriginalFrameTime * 2);
    ASSERT_NE(world->Actors()[0].position, world->Actors()[3].position);
    EXPECT_EQ(world->ModelPlacement(Shadow).origin, world->Actors()[0].position);
    EXPECT_EQ(world->ModelPlacement(Shadow).scale, world->Actors()[0].scale);
}

// 0x50db57..0x510a7a: with world 54 the list runs the same tail of 0x50ba30 as the game (DrawCharacterTail). The
// light of what hangs (+0x3b4, 0x50db94) is [ebp−0x44] plus +0xf4: scene 4's fixed 0.4 (0x50cc29), or the 0.5 the
// hero's color branch leaves there (0x50d231).
TEST(CharacterSelectSceneTest, TheListRunsTheTailOfTheGameWithTheLightOfSceneFour)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, true, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(TwoWingedCharacters()));

    static_cast<void>(tested.Frame());

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    // Slot 0 is the published hero: 0x50d231 overwrites its [ebp−0x44] with 0.5 (the selection's trace: Helper02
    // with 1.5 on the chosen one). The others, 0.4 (0x50cc32).
    EXPECT_EQ(world.Actors()[0].drawnLight, glm::vec3(0.5f));
    EXPECT_EQ(world.Actors()[3].drawnLight, glm::vec3(0.4f));
}

// The rand() drawn from `before` to `after` (the CRT's LCG), up to 100000.
int DrawsBetween(Client::Crt::CrtRandom before, std::uint32_t after)
{
    for (int draws = 0; draws <= 100000; ++draws)
    {
        if (before.State() == after)
            return draws;
        static_cast<void>(before.Next());
    }
    return -1;
}

// 0x50cca9..0x50d211 in scene 4: the published hero (0x743a170, slot 0 since WinMain) opens and closes the own record
// for its color on each frame of the original, even though the scene then gives it 0.5 plus +0xf4 (0x50d219). With
// the record opened by another it does not close it; closed, 3848 more rand() in the draw.
TEST(CharacterSelectSceneTest, TheHeroOfTheListClosesTheOwnRecordForItsColor)
{
    using Client::Models::OriginalFrameTime;
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, true, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(TwoWingedCharacters()));
    ASSERT_EQ(world.HeroIndex(), 0u);
    const auto drawAt = [&tested](Client::Core::Duration clock)
    {
        auto& canvas = tested.target.BeginFrame(clock);
        tested.scene->Render(canvas);
        tested.target.Present();
    };
    drawAt(OriginalFrameTime);
    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();

    world.OwnRecordDepth() = 1;
    const Client::Crt::CrtRandom beforeHeld = cloth.random;
    drawAt(OriginalFrameTime * 2);
    const int held = DrawsBetween(beforeHeld, cloth.random.State());
    EXPECT_EQ(world.OwnRecordDepth(), 1);

    world.OwnRecordDepth() = 0;
    const Client::Crt::CrtRandom beforeClosed = cloth.random;
    drawAt(OriginalFrameTime * 3);
    const int closed = DrawsBetween(beforeClosed, cloth.random.State());

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    ASSERT_GE(held, 0);
    constexpr int Close = Client::Models::OwnRecordCloseRandoms;
    EXPECT_LT(held, Close);
    EXPECT_GE(closed, Close);
    // The 54's objects and effects take a few rand() more or less from one frame to another.
    EXPECT_NEAR(closed - held, Close, 16);
    EXPECT_EQ(world.OwnRecordDepth(), 0);
}

// 0x510abd: the raven of a Dark Lord in the list (EquipSelectionActor) is drawn at the end of its 0x50ba30 (0x420df0
// → 0x4182f0), also in the selection, with its trapezoid: in a frame of the original it leaves its pose in the global
// buffer.
TEST(CharacterSelectSceneTest, TheRavenOfALordInTheListIsDrawnAfterHim)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, true, false, &selection, &world, &cloth);
    tested.models.EnableRaven();
    CharacterEntryFields lord{.slot = 4, .classByte = 0x80};
    lord.equipment[0] = 0xff;
    lord.equipment[11] = 0xf0;
    lord.equipment[1] = 5;
    lord.equipment[12] = 0xa0;
    lord.equipment[4] = 3;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({lord}));
    ASSERT_TRUE(world.Actors()[4].darkSpirit.has_value());
    ASSERT_FALSE(world.PoseCarry().models.contains(Client::Tables::Word(Client::Pets::DarkSpiritModel)));
    // It spawns at the center of cell (0, 0), out of view, and flies toward its owner: here it has arrived.
    world.Actors()[4].darkSpirit->position = world.Actors()[4].position + glm::vec3(0.0f, 0.0f, 250.0f);

    static_cast<void>(tested.Frame());

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    EXPECT_TRUE(world.PoseCarry().models.contains(Client::Tables::Word(Client::Pets::DarkSpiritModel)));
    EXPECT_FALSE(world.Actors()[4].darkSpirit->pose.empty());
}

// The cloths of the list take the world's time (0x50db0c): at 60 a draw runs 2 of the original frame's 5 substeps.
TEST(CharacterSelectSceneTest, TheClothsDrawWithTheWorldsTime)
{
    const auto drawsOfAFrameAt = [](Client::Kernel::StepRate rate)
    {
        const auto world = std::make_unique<Client::Kernel::WorldState>();
        Client::Kernel::StepTime time(rate);
        time.Advance();
        world->LendStepTime(time);
        Client::FrontEnd::SelectionState selection(*world, world->States().guild);
        Client::Models::ClothWorld cloth;
        EXPECT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
        Harness tested(true, true, false, &selection, world.get(), &cloth);
        tested.models.EnableRaven();
        CharacterEntryFields lord{.slot = 4, .classByte = 0x80};
        lord.equipment[1] = 5;
        lord.equipment[12] = 0xa0;
        lord.equipment[4] = 3;
        EXPECT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({lord}));
        const auto drawAt = [&tested](Client::Core::Duration clock)
        {
            auto& canvas = tested.target.BeginFrame(clock);
            tested.scene->Render(canvas);
            tested.target.Present();
        };
        drawAt(Client::Models::OriginalFrameTime);
        const Client::Crt::CrtRandom before = cloth.random;
        drawAt(Client::Models::OriginalFrameTime * 2);
        EXPECT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
        return DrawsBetween(before, cloth.random.State());
    };

    const int original = drawsOfAFrameAt(Client::Kernel::StepRate::Original);
    const int sixty = drawsOfAFrameAt(Client::Kernel::StepRate::Sixty);

    // The lord's hair and cloak, 3 substeps fewer, each with the counter's 4 rand() (0x4552a0); the 54's objects and
    // effects take a few more or fewer.
    constexpr int OriginalSubsteps = 5;
    constexpr int SixtySubsteps = 2;
    constexpr int LordsCloths = 2;
    constexpr int CounterRandoms = 4;
    ASSERT_GT(original, 0);
    EXPECT_GE(original - sixty, (OriginalSubsteps - SixtySubsteps) * LordsCloths * CounterRandoms)
        << original << " and " << sixty;
}

// Q-C410: 0x63e3e0 builds the preview with 0x511290 (0x63e409), which sets its +0x11c to 1 and gives it its buffer
// (+0x120); 0x63e637 → 0x50ba30 → 0x602e90 → 0x5ffdf0 poses it there (0x5fff13..0x5fff4c). It does not reach the
// global one.
TEST(CharacterSelectSceneTest, ThePreviewGoesToItsOwnBonesAndNeverToTheGlobalPose)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(tested, 1));
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    tested.ClickAt(CreateButton);
    Client::Kernel::ActorState& preview = selection.PreviewActor();
    preview.bodyPose.clear();

    const std::vector<FrameEvent> passes = ModelPasses(tested.Frame());

    const auto drawn = std::ranges::find_if(passes, [](const FrameEvent& pass)
                                            { return pass.pass.has_value() && pass.pass->viewport.z == 410; });
    ASSERT_NE(drawn, passes.end());
    EXPECT_FALSE(drawn->modelVertices.empty());
    EXPECT_FALSE(world.PoseCarry().models.contains(preview.type));
    EXPECT_FALSE(preview.bodyPose.empty());
    EXPECT_EQ(tested.scene->Failure(), std::nullopt);
}

// 0x63e637 → 0x50ba30 → 0x5ffdf0 (0x50baed) and 0x602e90 (0x50bd81), always with the second argument at 1: 0x4eb860
// with the flag at 0 leaves in +0x120 the bones in the model, without the class's scale (6.05 with the 1) or the
// position, and 0x4ebc80 runs with Translate at 1: the per-vertex light (0x4ecc30 with +0x44) takes each normal only
// rotated by its bone, unscaled.
TEST(CharacterSelectSceneTest, ThePreviewPosesInItsModelAndLightsItsUnscaledNormals)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, false, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(WriteNewFace(tested, 1));
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith({}));
    tested.ClickAt(CreateButton);
    Client::Kernel::ActorState& preview = selection.PreviewActor();
    preview.bodyPose.clear();

    const std::vector<FrameEvent> passes = ModelPasses(tested.Frame());

    ASSERT_EQ(tested.scene->Failure(), std::nullopt);
    ASSERT_EQ(preview.scale, 6.05f);
    const auto drawn = std::ranges::find_if(passes, [](const FrameEvent& pass)
                                            { return pass.pass.has_value() && pass.pass->viewport.z == 410; });
    ASSERT_NE(drawn, passes.end());
    // The NewFace's two bones that are not dummy, without the scale: each column of the rotation, of length 1.
    ASSERT_GE(preview.bodyPose.size(), 3u);
    for (std::size_t bone = 0; bone < 2; ++bone)
        for (int column = 0; column < 3; ++column)
            EXPECT_NEAR(glm::length(glm::vec3(preview.bodyPose[bone][column])), 1.0f, 1e-5f) << bone << ", " << column;
    // The selection draws the NewFace02.bmd of the repo's Data. Each corner of its mesh 0 goes with the model's color
    // times the light of its normal rotated by those bones (SkinMesh, unscaled): the same base in all.
    std::ifstream file(Client::Tests::RepoDataDir() / "Logo" / "NewFace02.bmd", std::ios::binary);
    const std::vector<char> raw{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const auto face = Client::Data::Models::LoadBmd(std::as_bytes(std::span(raw)));
    ASSERT_TRUE(face.HasValue());
    ASSERT_FALSE(face.Value().meshes.empty());
    const Client::Data::Models::Mesh& mesh = face.Value().meshes[0];
    Client::Models::SkinnedMesh unscaled;
    ASSERT_TRUE(Client::Models::SkinMesh(mesh, preview.bodyPose, {}, unscaled));
    ASSERT_FALSE(mesh.triangles.empty());
    ASSERT_GE(drawn->modelVertices.size(), 3 * mesh.triangles.size());
    const auto lightOf = [&](std::size_t triangle, std::size_t corner)
    {
        const auto normal = static_cast<std::size_t>(mesh.triangles[triangle].normals[corner]);
        return Client::Models::NormalLight(unscaled.normals[normal]);
    };
    const float base = drawn->modelVertices[0].color.red / lightOf(0, 0);
    for (std::size_t triangle = 0; triangle < mesh.triangles.size(); ++triangle)
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            const float expected = base * lightOf(triangle, corner);
            EXPECT_NEAR(drawn->modelVertices[3 * triangle + corner].color.red, expected, 1e-5f * expected)
                << triangle << ", " << corner;
        }
}

// 0x6347e9..0x6348dc: with world 54, the chosen living one takes its light to 1 and adds it to the dynamic buffer at
// its place (0x5f9780, radius 1) before the terrain; after the characters, its light stays at 0.15 and it lends the
// two 0x729 (/0 and /1) of scale 1 and without owner. Every frame lends two more, also without a step between.
TEST(CharacterSelectSceneTest, TheChosenOneGlowsAndRaisesItsTwoChaseLightsOnNativeFrames)
{
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState selection(world, world.States().guild);
    Client::Models::ClothWorld cloth;
    ASSERT_NO_FATAL_FAILURE(RetainLoginTerrain(selection));
    Harness tested(true, true, false, &selection, &world, &cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(TwoWingedCharacters()));
    tested.online.session.ChooseCharacter(std::uint8_t{3});
    ASSERT_NE(tested.online.session.ChosenCharacter(), nullptr);
    tested.Step();
    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    ASSERT_EQ(Client::Maps::Number(world.CurrentMap()), 54);

    static_cast<void>(tested.Frame());

    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    const auto& chosen = world.Actors()[3];
    EXPECT_EQ(chosen.light, glm::vec3(std::bit_cast<float>(0x3e19999au)));
    EXPECT_EQ(world.Actors()[0].light, glm::vec3(0.0f));
    const auto chaseLights = [&world]
    {
        std::vector<const Client::Particles::Particle*> found;
        for (const auto& particle : world.Particles().All())
        {
            if (particle.alive && particle.type == Client::Particles::ChaseLightParticle)
                found.push_back(&particle);
        }
        return found;
    };
    const auto lights = chaseLights();
    ASSERT_EQ(lights.size(), 2u);
    EXPECT_EQ(lights[0]->subtype, 0);
    EXPECT_EQ(lights[1]->subtype, 1);
    EXPECT_EQ(lights[1]->texture, Client::Particles::ChaseLightImpactTexture);
    for (const auto* light : lights)
    {
        EXPECT_EQ(light->light, glm::vec3(std::bit_cast<float>(0x3e19999au)));
        EXPECT_EQ(light->typedOwner, Client::Particles::ParticleOwner{});
    }
    const auto cellX = static_cast<std::uint8_t>(chosen.position.x / 100.0f);
    const auto cellY = static_cast<std::uint8_t>(chosen.position.y / 100.0f);
    const auto& lit =
        tested.states.terrain.dynamicLight.Lighting().cells[Client::Data::Terrain::CellIndex(cellX, cellY)];
    EXPECT_GT(lit[0], 0.0f);

    static_cast<void>(tested.Frame());
    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    EXPECT_EQ(chaseLights().size(), 4u);
}

// The F1 02 the client sent, without the XOR32 (the account's F1 01 goes before).
std::vector<Client::Network::Packet> LogoutsSent(const Harness& tested)
{
    Client::Network::PacketSerials serials;
    std::vector<Client::Network::Packet> found;
    for (const Client::Network::Packet& packet :
         Client::Tests::AsTheGameServerReceives(tested.online.socket.sent, serials).packets)
    {
        if (packet.Opcode() != Client::Network::Opcode{0xF1})
        {
            continue;
        }
        Client::Network::Packet clear = Client::Network::Xor32Decode(packet);
        if (clear.Bytes().size() > 3 && clear.Bytes()[3] == std::byte{0x02})
        {
            found.push_back(std::move(clear));
        }
    }
    return found;
}

bool DrawsTheSlot(const std::vector<FrameEvent>& events, TextureSlot slot)
{
    return std::ranges::find(events, std::optional<TextureSlot>{slot}, &FrameEvent::texture) != events.end();
}

// The selection's Esc window: Esc opens it with the scene free (0x6344ce), and with it open Enter does not enter
// (0x634341). Its 1 (0x647e08) sends the C3 F1 02 02 with two CRT rand() (0x648241 and the serial of 0x5767913,
// Models/LogicalAccess) and closes the Esc window and the bar. A click on the frame, outside the buttons, does
// nothing. Going back to the list, with the GS reply, belongs to CL9 (Q-C79).
TEST(CharacterSelectSceneTest, TheEscapeWindowAsksToJoinAnotherServer)
{
    static constexpr TextureSlot EscapeButtons{0x72f};
    constexpr TextureSlot Bar{0xf};
    const auto openTheWindow = [](Harness& tested)
    {
        ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
        tested.ClickAt(tested.OnScreen(3));
        ASSERT_NE(tested.online.session.ChosenCharacter(), nullptr);
        tested.Tap(Key::Escape);
        ASSERT_TRUE(DrawsTheSlot(tested.Frame(), EscapeButtons));
        tested.Tap(Key::Enter);
        ASSERT_EQ(tested.scene->Next(), std::nullopt);
    };
    const auto layoutOf = [](const Harness& tested)
    {
        const auto line = tested.store.Find(TextureSlot{0x72d});
        EXPECT_TRUE(line.has_value());
        return Client::FrontEnd::LayoutEscapeWindow(PixelSize{640, 480}, 10, line ? line->texture.textureHeight : 1);
    };
    Client::Models::ClothWorld joinedCloth;
    Harness joined(true, false, false, nullptr, nullptr, &joinedCloth);
    ASSERT_NO_FATAL_FAILURE(openTheWindow(joined));
    Client::Models::ClothWorld stayedCloth;
    Harness stayed(true, false, false, nullptr, nullptr, &stayedCloth);
    ASSERT_NO_FATAL_FAILURE(openTheWindow(stayed));
    const Client::FrontEnd::EscapeWindowLayout layout = layoutOf(joined);
    const Client::Ui::Rect server = layout.buttons[1];

    joined.ClickAt({static_cast<float>(server.x + 5), static_cast<float>(server.y + 5)});
    stayed.ClickAt({static_cast<float>(layout.frame.x + 2), static_cast<float>(layout.frame.y + 2)});

    const std::vector<Client::Network::Packet> sent = LogoutsSent(joined);
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_TRUE(Client::Tests::SameBytes(sent[0].Bytes(), Client::Tests::Bytes({0xC1, 0x05, 0xF1, 0x02, 0x02})));
    EXPECT_TRUE(LogoutsSent(stayed).empty());
    EXPECT_EQ(DrawsBetween(stayedCloth.random, joinedCloth.random.State()), 2);
    const std::vector<FrameEvent> left = joined.Frame();
    EXPECT_FALSE(DrawsTheSlot(left, EscapeButtons));
    EXPECT_FALSE(DrawsTheSlot(left, Bar));
    const std::vector<FrameEvent> open = stayed.Frame();
    EXPECT_TRUE(DrawsTheSlot(open, EscapeButtons));
    EXPECT_TRUE(DrawsTheSlot(open, Bar));
    EXPECT_EQ(joined.online.session.State(), SessionState::ChoosingCharacter);
    EXPECT_EQ(joined.scene->Next(), std::nullopt);
}

// At 60 the Esc window's windows take the step's share of a second (0x63778c): the exit's countdown (0x647d47) still
// lasts five seconds.
TEST(CharacterSelectSceneTest, AtSixtyTheExitCountdownLastsFiveSeconds)
{
    const auto world = std::make_unique<Client::Kernel::WorldState>();
    Client::Kernel::StepTime time(Client::Kernel::StepRate::Sixty);
    world->LendStepTime(time);
    Harness tested(true, false, false, nullptr, world.get());
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
    tested.Tap(Key::Escape);
    const auto line = tested.store.Find(TextureSlot{0x72d});
    ASSERT_TRUE(line.has_value());
    const Client::Ui::Rect exit =
        Client::FrontEnd::LayoutEscapeWindow(PixelSize{640, 480}, 10, line->texture.textureHeight).buttons[0];
    tested.ClickAt({static_cast<float>(exit.x + 5), static_cast<float>(exit.y + 5)});
    const auto stepFor = [&](int steps)
    {
        for (int step = 0; step < steps; ++step)
        {
            time.Advance();
            tested.Step();
        }
    };

    stepFor(270);
    EXPECT_FALSE(tested.scene->WantsToQuit()) << "4.5 s";
    stepFor(60);
    EXPECT_TRUE(tested.scene->WantsToQuit()) << "5.5 s";
}

// The selection's options (in mode 4 between the Esc window and the bar), with the world: the Esc window's 2 opens the
// options panel over a chosen character.
struct SelectionWithThePanel
{
    SelectionWithThePanel() : tested(true, false, false, nullptr, &world, nullptr, true, nullptr, gui.host.get(), &live)
    {
    }

    // The panel's Aceptar over 800 x 600 in place of 640 x 480: the question for the new screen is open.
    void AcceptANewResolution()
    {
        ASSERT_NO_FATAL_FAILURE(OpenThePanel());
        ClickOnThePanel(393.3f, 153.2f);
        ClickOnThePanel(393.3f, 183.6f);
        ClickOnThePanel(275.8f, 281.1f);
        ASSERT_TRUE(gui.KeepScreenOpen());
    }

    void OpenThePanel()
    {
        ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoice());
        tested.ClickAt(tested.OnScreen(3));
        ASSERT_NE(tested.online.session.ChosenCharacter(), nullptr);
        const auto line = tested.store.Find(TextureSlot{0x72d});
        ASSERT_TRUE(line.has_value());
        const Client::FrontEnd::EscapeWindowLayout escape =
            Client::FrontEnd::LayoutEscapeWindow(PixelSize{640, 480}, 10, line->texture.textureHeight);
        tested.Tap(Key::Escape);
        const Client::Ui::Rect button = escape.buttons[2];
        tested.ClickAt({static_cast<float>(button.x + 5), static_cast<float>(button.y + 5)});
    }

    // A click on the panel at (x, y) of the Hud canvas, offered to the GUI host first as Main does, a step for the
    // press and one for the release.
    void ClickOnThePanel(float x, float y)
    {
        gui.host->Update();
        tested.Step();
        Offer({.kind = InputEvent::Kind::Motion, .x = x, .y = y});
        gui.host->Update();
        tested.Step();
        Offer({.kind = InputEvent::Kind::ButtonDown, .button = Client::Input::MouseButton::Left});
        gui.host->Update();
        tested.Step();
        Offer({.kind = InputEvent::Kind::ButtonUp, .button = Client::Input::MouseButton::Left});
        gui.host->Update();
        tested.Step();
    }

    void Offer(const InputEvent& event)
    {
        if (!gui.host->Offer(event, tested.input))
            tested.input.Apply(event);
    }

    Client::Tests::OptionsPanelHost gui{PixelSize{640, 480}};
    Client::Tests::LiveScreenSettings live;
    Client::Kernel::WorldState world;
    Harness tested;
};

TEST(CharacterSelectSceneTest, TheEscapeWindowsOptionsOpenThePanel)
{
    SelectionWithThePanel selection;
    ASSERT_NO_FATAL_FAILURE(selection.OpenThePanel());

    EXPECT_TRUE(selection.gui.PanelOpen());
}

// 0x634341, +0x7f4: with the options open, Enter does not enter.
TEST(CharacterSelectSceneTest, EnterDoesNotEnterWithThePanelOpen)
{
    SelectionWithThePanel selection;
    ASSERT_NO_FATAL_FAILURE(selection.OpenThePanel());

    selection.tested.Tap(Key::Enter);

    EXPECT_EQ(selection.tested.scene->Next(), std::nullopt);
}

// The Enter that keeps a new screen is the question's: it does not enter the game.
TEST(CharacterSelectSceneTest, EnterKeepsTheNewScreenAndDoesNotEnterTheGame)
{
    SelectionWithThePanel selection;
    ASSERT_NO_FATAL_FAILURE(selection.AcceptANewResolution());
    const std::size_t sentBefore = selection.tested.online.socket.sent.size();

    selection.tested.Tap(Key::Enter);

    EXPECT_FALSE(selection.gui.KeepScreenOpen());
    EXPECT_EQ(selection.live.screens, std::vector<std::string>{std::string(Client::Tests::NewScreen)});
    EXPECT_EQ(selection.tested.scene->Next(), std::nullopt);
    EXPECT_EQ(selection.tested.online.socket.sent.size(), sentBefore);
}

// A press and its release inside one frame is still the Enter, as in the game (Q-C630).
TEST(CharacterSelectSceneTest, AnEnterPressedAndReleasedInOneFrameKeepsTheNewScreen)
{
    SelectionWithThePanel selection;
    ASSERT_NO_FATAL_FAILURE(selection.AcceptANewResolution());

    selection.Offer({.kind = InputEvent::Kind::KeyDown, .key = Key::Enter});
    selection.Offer({.kind = InputEvent::Kind::KeyUp, .key = Key::Enter});
    selection.gui.host->Update();
    selection.tested.Step();

    EXPECT_FALSE(selection.gui.KeepScreenOpen());
    EXPECT_EQ(selection.live.screens, std::vector<std::string>{std::string(Client::Tests::NewScreen)});
}

// Esc closes the panel and does not open the Esc window again with the same press.
TEST(CharacterSelectSceneTest, EscClosesThePanelAndNotTheEscapeWindow)
{
    static constexpr TextureSlot EscapeButtons{0x72f};
    SelectionWithThePanel selection;
    ASSERT_NO_FATAL_FAILURE(selection.OpenThePanel());

    selection.tested.Tap(Key::Escape);

    EXPECT_FALSE(selection.gui.PanelOpen());
    EXPECT_FALSE(DrawsTheSlot(selection.tested.Frame(), EscapeButtons));
}
// With a list of the panel open (the resolution's, on Pantalla), Esc closes the list and the panel stays.
TEST(CharacterSelectSceneTest, EscWithAListOpenKeepsThePanel)
{
    SelectionWithThePanel selection;
    ASSERT_NO_FATAL_FAILURE(selection.OpenThePanel());
    selection.ClickOnThePanel(393.3f, 153.2f);

    selection.tested.Tap(Key::Escape);

    EXPECT_TRUE(selection.gui.PanelOpen());
}

// 0x63ca20: the balloons draw right after the messages (flushes 0 and 1, the notices and the area).
TEST(CharacterSelectSceneTest, TheMessagesDrawInTheFirstFlushes)
{
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    Client::Ui::MessageAreaState& area = with.world.States().chat.area;
    area = {};
    area.notices[0] = Client::Ui::NoticeRow{.text = "aviso", .highlighted = 1};
    area.noticeCount = 1;
    area.rows[static_cast<std::size_t>(area.firstShown)] =
        Client::Ui::MessageAreaRow{.name = "Zorzal", .text = "hola", .type = Client::Ui::ChatMessage};
    area.count = 120;
    // The scene's own draw: the notice in the first flush and the row in the second, read as drawn.
    std::vector<std::vector<std::string>> texts;
    tested.target.onGui = [&tested, &texts](const Client::Render::GuiDrawList& list)
    { texts.push_back(Client::Tests::DecodedGuiTexts(list, tested.documents->store)); };

    static_cast<void>(tested.Frame());

    tested.target.onGui = {};
    ASSERT_GT(texts.size(), 2u);
    EXPECT_NE(std::ranges::find(texts[0], "aviso"), texts[0].end()) << testing::PrintToString(texts[0]);
    EXPECT_NE(std::ranges::find(texts[1], "Zorzal: hola"), texts[1].end()) << testing::PrintToString(texts[1]);
}

// Each balloon keeps its class's name: a change of language reads it again.
TEST(CharacterSelectSceneTest, TheBalloonsNameTheClassesInTheNewLanguage)
{
    constexpr std::size_t Wizard = Client::Tables::Texts::DarkWizardText;
    SelectionWithItsWorld with;
    Harness tested(true, false, false, &with.selection, &with.world, &with.cloth);
    *tested.data.text = Client::Tests::MakeTextTable({{Wizard, "Mago"}});
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheChoiceWith(Bare(TwoCharacters())));
    std::vector<std::string> texts;
    tested.target.onGui = [&tested, &texts](const Client::Render::GuiDrawList& list)
    { std::ranges::copy(Client::Tests::DecodedGuiTexts(list, tested.documents->store), std::back_inserter(texts)); };
    const auto named = [&texts](std::string_view name)
    { return std::ranges::any_of(texts, [name](const std::string& text) { return text.starts_with(name); }); };
    static_cast<void>(tested.Frame());
    ASSERT_TRUE(named("Mago ")) << testing::PrintToString(texts);

    const Client::I18n::Catalog catalog = Client::Tests::CatalogOf(Client::Tests::PoEntry(Wizard, "Mago", "Wizard"));
    tested.data.text->Translate(&catalog);
    tested.scene->TextsChanged();
    texts.clear();
    static_cast<void>(tested.Frame());

    tested.target.onGui = {};
    EXPECT_TRUE(named("Wizard ")) << testing::PrintToString(texts);
    EXPECT_FALSE(named("Mago ")) << testing::PrintToString(texts);
}
} // namespace
