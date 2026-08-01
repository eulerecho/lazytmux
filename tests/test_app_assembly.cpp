#include <lazytmux/app.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace lazytmux {
namespace {

struct RecordedCall {
    std::vector<std::string> args;
};

struct FakeRunner {
    std::vector<RecordedCall> output_calls;
    std::vector<RecordedCall> status_calls;
    bool multi_session{};

    [[nodiscard]] tmux::CommandRunner command_runner() {
        return tmux::CommandRunner{
            .run = [this](std::span<const std::string> args,
                          const tmux::RunConfig&) -> Result<std::string> {
                output_calls.push_back(RecordedCall{
                    .args = std::vector<std::string>{args.begin(), args.end()},
                });
                if (!args.empty() && args[0] == "display-message") {
                    return "12899|||1|||1776464199\n";
                }
                if (!args.empty() && args[0] == "list-clients") {
                    return "46640|||dev|||/dev/pts/2|||xterm-256color\n";
                }
                if (!args.empty() && args[0] == "list-sessions") {
                    if (multi_session) {
                        return "$1|||dev|||1|||0|||100\n$2|||ops|||1|||0|||200\n";
                    }
                    return "$1|||dev|||1|||0|||100\n";
                }
                if (!args.empty() && args[0] == "list-windows") {
                    if (multi_session && args.size() > 1 && args[1] == "-a") {
                        return "dev|||0|||@1|||editor|||1|||1\nops|||0|||@9|||logs|||1|||1\n";
                    }
                    if (multi_session && args.size() > 2 && args[2] == "ops") {
                        return "ops|||0|||@9|||logs|||1|||1\n";
                    }
                    return "dev|||0|||@1|||editor|||1|||1\n";
                }
                if (!args.empty() && args[0] == "list-panes") {
                    if (multi_session && args.size() > 1 && args[1] == "-a") {
                        return "@1|||0|||%1|||nvim|||/repo|||1\n@9|||0|||%9|||tail|||/ops|||1\n";
                    }
                    if (multi_session && args.size() > 2 && args[2] == "@9") {
                        return "@9|||0|||%9|||tail|||/ops|||1\n";
                    }
                    return "@1|||0|||%1|||nvim|||/repo|||1\n";
                }
                if (!args.empty() && args[0] == "capture-pane") {
                    if (multi_session && std::ranges::find(args, "%9") != args.end()) {
                        return "ops capture\n";
                    }
                    return "ready\n";
                }
                return "";
            },
            .run_status = [this](std::span<const std::string> args,
                                 const tmux::RunConfig&) -> Result<bool> {
                status_calls.push_back(RecordedCall{
                    .args = std::vector<std::string>{args.begin(), args.end()},
                });
                return true;
            },
        };
    }
};

snapshots::Snapshot snapshot(std::filesystem::path path) {
    return snapshots::Snapshot{
        .path = std::move(path),
        .timestamp =
            snapshots::Timestamp{
                .year = 2026,
                .month = 5,
                .day = 3,
                .hour = 15,
                .minute = 0,
                .second = 0,
            },
        .session_count = 1,
        .window_count = 1,
        .session_names = {"dev"},
        .windows = {{"dev", "editor"}},
    };
}

std::vector<snapshots::Snapshot> many_snapshots() {
    std::vector<snapshots::Snapshot> snapshots;
    snapshots.reserve(32);
    for (int index = 0; index < 32; ++index) {
        snapshots.push_back(
            snapshot("/tmp/tmux_resurrect_20260503T1500" + std::to_string(index) + ".txt"));
    }
    return snapshots;
}

ftxui::Screen render_to_screen(const App& app, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, app.render(width, height));
    return screen;
}

std::string render_to_string(const App& app, int width = 100, int height = 30) {
    auto screen = render_to_screen(app, width, height);
    std::string text;
    for (int y = 0; y < screen.dimy(); ++y) {
        for (int x = 0; x < screen.dimx(); ++x) {
            const auto& character = screen.PixelAt(x, y).character;
            text += character.empty() ? " " : character;
        }
        text += '\n';
    }
    return text;
}

std::optional<std::size_t> first_column_of(std::string_view rendered, std::string_view needle) {
    std::size_t line_start = 0;
    while (line_start <= rendered.size()) {
        const auto line_end = rendered.find('\n', line_start);
        const auto line =
            rendered.substr(line_start,
                            line_end == std::string_view::npos ? rendered.size() - line_start
                                                               : line_end - line_start);
        const auto column = line.find(needle);
        if (column != std::string_view::npos) {
            return column;
        }
        if (line_end == std::string_view::npos) {
            break;
        }
        line_start = line_end + 1;
    }
    return std::nullopt;
}

bool has_selection_pixel(const ftxui::Screen& screen, int max_x) {
    for (int y = 0; y < screen.dimy(); ++y) {
        for (int x = 0; x < std::min(screen.dimx(), max_x); ++x) {
            if (screen.PixelAt(x, y).background_color ==
                ui::theme_color(config::Theme{}.selected_bg)) {
                return true;
            }
        }
    }
    return false;
}

App make_app(FakeRunner& fake, bool inside_tmux = false) {
    return App{AppDependencies{
        .tmux_runner = fake.command_runner(),
        .run_config = {},
        .snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> {
            return std::vector<snapshots::Snapshot>{
                snapshot("/tmp/tmux_resurrect_20260503T150000.txt"),
            };
        },
        .template_materializer = {},
        .snapshot_restorer = {},
        .snapshot_deleter = {},
        .session_visit_recorder = {},
        .inside_tmux = inside_tmux,
        .current_pane = {},
    }};
}

TEST(AppAssemblyTest, RefreshAllPopulatesAndRendersPanels) {
    FakeRunner fake;
    auto app = make_app(fake);

    const auto refreshed = app.refresh_all();

    ASSERT_TRUE(refreshed.has_value()) << refreshed.error().display();
    const auto rendered = render_to_string(app);
    EXPECT_NE(rendered.find("Status"), std::string::npos);
    EXPECT_NE(rendered.find("Sessions"), std::string::npos);
    EXPECT_NE(rendered.find("Windows"), std::string::npos);
    EXPECT_NE(rendered.find("Panes"), std::string::npos);
    EXPECT_NE(rendered.find("Snapshots"), std::string::npos);
    EXPECT_NE(rendered.find("Session Overview"), std::string::npos);
    EXPECT_NE(rendered.find("editor"), std::string::npos);
}

TEST(AppAssemblyTest, UsesLazygitPanelLayout) {
    FakeRunner fake;
    auto app = make_app(fake);

    ASSERT_TRUE(app.refresh_all().has_value());
    const auto rendered = render_to_string(app, 160, 40);

    EXPECT_NE(rendered.find("[1]-Status"), std::string::npos);
    EXPECT_NE(rendered.find("[2]-Sessions"), std::string::npos);
    EXPECT_NE(rendered.find("[0]-Session Overview"), std::string::npos);
    EXPECT_NE(rendered.find("g: search | ?: help | q: quit"), std::string::npos);

    const auto sessions_column = first_column_of(rendered, "[2]-Sessions");
    const auto capture_column = first_column_of(rendered, "[0]-Session Overview");
    ASSERT_TRUE(sessions_column.has_value());
    ASSERT_TRUE(capture_column.has_value());
    EXPECT_LT(*sessions_column, 5U);
    EXPECT_GT(*capture_column, 44U);
}

TEST(AppAssemblyTest, SidebarPanelsStayVisibleWithManySnapshots) {
    FakeRunner fake;
    auto app = App{AppDependencies{
        .tmux_runner = fake.command_runner(),
        .run_config = {},
        .snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> {
            return many_snapshots();
        },
        .template_materializer = {},
        .snapshot_restorer = {},
        .snapshot_deleter = {},
        .session_visit_recorder = {},
        .current_pane = {},
    }};

    ASSERT_TRUE(app.refresh_all().has_value());
    const auto rendered = render_to_string(app, 160, 40);

    EXPECT_NE(rendered.find("[2]-Sessions"), std::string::npos);
    EXPECT_NE(rendered.find("[3]-Windows"), std::string::npos);
    EXPECT_NE(rendered.find("[4]-Panes"), std::string::npos);
    EXPECT_NE(rendered.find("[5]-Snapshots"), std::string::npos);
}

TEST(AppAssemblyTest, SnapshotSelectionScrollsInSidebar) {
    FakeRunner fake;
    auto app = App{AppDependencies{
        .tmux_runner = fake.command_runner(),
        .run_config = {},
        .snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> {
            return many_snapshots();
        },
        .template_materializer = {},
        .snapshot_restorer = {},
        .snapshot_deleter = {},
        .session_visit_recorder = {},
        .current_pane = {},
    }};

    ASSERT_TRUE(app.refresh_all().has_value());
    EXPECT_TRUE(app.handle_key(ui::Key::character('5'), 100));
    for (int index = 0; index < 20; ++index) {
        (void)app.handle_key(ui::Key::named(ui::KeyCode::kArrowDown), 110 + index);
    }
    const auto screen = render_to_screen(app, 160, 40);

    EXPECT_TRUE(has_selection_pixel(screen, 44));
}

TEST(AppAssemblyTest, DefaultKeymapFocusesPanelsAndFilter) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    ASSERT_TRUE(app.shell().focus().current().has_value());
    EXPECT_EQ(app.shell().focus().current()->as_str(), "sessions");

    EXPECT_TRUE(app.handle_key(ui::Key::character('/'), 110));
    EXPECT_TRUE(app.state().filter(PanelKind::kSessions).is_active());
}

TEST(AppAssemblyTest, SessionNavigationRefreshesDependentPanels) {
    FakeRunner fake;
    fake.multi_session = true;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());

    ASSERT_TRUE(app.state().selected_session().has_value());
    ASSERT_TRUE(app.state().selected_window().has_value());
    ASSERT_TRUE(app.state().selected_pane().has_value());
    EXPECT_EQ(app.state().selected_session()->as_str(), "dev");
    EXPECT_EQ(app.state().selected_window()->as_str(), "@1");
    EXPECT_EQ(app.state().selected_pane()->as_str(), "%1");

    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowDown), 110));

    ASSERT_TRUE(app.state().selected_session().has_value());
    ASSERT_TRUE(app.state().selected_window().has_value());
    ASSERT_TRUE(app.state().selected_pane().has_value());
    EXPECT_EQ(app.state().selected_session()->as_str(), "ops");
    EXPECT_EQ(app.state().selected_window()->as_str(), "@9");
    EXPECT_EQ(app.state().selected_pane()->as_str(), "%9");

    const auto rendered = render_to_string(app, 160, 40);
    EXPECT_NE(rendered.find("logs"), std::string::npos);
    EXPECT_NE(rendered.find("tail"), std::string::npos);
    EXPECT_NE(rendered.find("Session Overview"), std::string::npos);
}

TEST(AppAssemblyTest, ContextualMainPanelSwitchesBetweenOverviewAndCapture) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());

    auto rendered = render_to_string(app, 160, 40);
    EXPECT_NE(rendered.find("[0]-Session Overview"), std::string::npos);
    EXPECT_NE(rendered.find("windows"), std::string::npos);

    EXPECT_TRUE(app.handle_key(ui::Key::character('4'), 100));
    rendered = render_to_string(app, 160, 40);
    EXPECT_NE(rendered.find("[0]-Pane Capture"), std::string::npos);
    EXPECT_NE(rendered.find("ready"), std::string::npos);
}

TEST(AppAssemblyTest, ContextualMainPanelShowsSnapshotDateAndSnapshotViews) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('5'), 100));
    auto rendered = render_to_string(app, 160, 40);
    EXPECT_NE(rendered.find("[0]-Snapshot Group"), std::string::npos);
    EXPECT_NE(rendered.find("latest snapshot"), std::string::npos);
    EXPECT_NE(rendered.find("dev"), std::string::npos);

    EXPECT_TRUE(app.handle_key(ui::Key::character('l'), 110));
    rendered = render_to_string(app, 160, 40);
    EXPECT_NE(rendered.find("[0]-Snapshot Overview"), std::string::npos);
    EXPECT_NE(rendered.find("tmux_resurrect_20260503T150000.txt"), std::string::npos);
    EXPECT_NE(rendered.find("editor"), std::string::npos);
}

TEST(AppAssemblyTest, VimKeysNavigateFocusedLists) {
    FakeRunner fake;
    fake.multi_session = true;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());
    ASSERT_TRUE(app.state().selected_session().has_value());
    EXPECT_EQ(app.state().selected_session()->as_str(), "dev");

    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::character('j'), 110));
    ASSERT_TRUE(app.state().selected_session().has_value());
    EXPECT_EQ(app.state().selected_session()->as_str(), "ops");

    EXPECT_TRUE(app.handle_key(ui::Key::character('k'), 120));
    ASSERT_TRUE(app.state().selected_session().has_value());
    EXPECT_EQ(app.state().selected_session()->as_str(), "dev");
}

TEST(AppAssemblyTest, HorizontalKeysMoveBetweenRelatedPanels) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    ASSERT_TRUE(app.shell().focus().current().has_value());
    EXPECT_EQ(app.shell().focus().current()->as_str(), "sessions");

    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowRight), 110));
    ASSERT_TRUE(app.shell().focus().current().has_value());
    EXPECT_EQ(app.shell().focus().current()->as_str(), "windows");

    EXPECT_TRUE(app.handle_key(ui::Key::character('l'), 120));
    ASSERT_TRUE(app.shell().focus().current().has_value());
    EXPECT_EQ(app.shell().focus().current()->as_str(), "panes");

    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowRight), 130));
    ASSERT_TRUE(app.shell().focus().current().has_value());
    EXPECT_EQ(app.shell().focus().current()->as_str(), "main");

    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowLeft), 140));
    ASSERT_TRUE(app.shell().focus().current().has_value());
    EXPECT_EQ(app.shell().focus().current()->as_str(), "panes");

    EXPECT_TRUE(app.handle_key(ui::Key::character('h'), 150));
    ASSERT_TRUE(app.shell().focus().current().has_value());
    EXPECT_EQ(app.shell().focus().current()->as_str(), "windows");

    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowLeft), 160));
    ASSERT_TRUE(app.shell().focus().current().has_value());
    EXPECT_EQ(app.shell().focus().current()->as_str(), "sessions");
}

TEST(AppAssemblyTest, HelpKeyOpensAndClosesHelpOverlay) {
    FakeRunner fake;
    auto app = make_app(fake);

    EXPECT_TRUE(app.handle_key(ui::Key::character('?'), 100));
    EXPECT_NE(render_to_string(app).find("show help"), std::string::npos);

    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEscape), 110));
    EXPECT_EQ(render_to_string(app).find("show help"), std::string::npos);
}

TEST(AppAssemblyTest, TemplatePickerChoosesDirectoryAndSessionName) {
    FakeRunner fake;
    std::optional<actions::MaterializeTemplate> materialized;
    auto app = App{AppDependencies{
        .tmux_runner = fake.command_runner(),
        .run_config = {},
        .snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> {
            return std::vector<snapshots::Snapshot>{};
        },
        .template_materializer = [&](const actions::MaterializeTemplate& action) -> Result<void> {
            materialized = action;
            return {};
        },
        .snapshot_restorer = {},
        .snapshot_deleter = {},
        .session_visit_recorder = {},
        .current_pane = {},
        .templates = {.map = {{tmux::TemplateName::from_validated("dev"),
                               config::Template{.windows = {{"editor", "nvim"}}}}},
                      .errors = {}},
    }};
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('T'), 100));
    EXPECT_NE(render_to_string(app).find("Materialize Template"), std::string::npos);
    EXPECT_TRUE(app.handle_key(ui::Key::character('d'), 110));
    EXPECT_TRUE(app.handle_key(ui::Key::character('e'), 120));
    EXPECT_TRUE(app.handle_key(ui::Key::character('v'), 130));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 140));
    EXPECT_NE(render_to_string(app).find("Working Directory"), std::string::npos);
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowDown), 150));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 160));
    EXPECT_TRUE(app.handle_key(ui::Key::character('u', true), 170));
    EXPECT_TRUE(
        app.handle_key(ui::Key::literal(std::filesystem::temp_directory_path().string()), 180));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 190));
    EXPECT_TRUE(app.handle_key(ui::Key::character('u', true), 200));
    EXPECT_TRUE(app.handle_key(ui::Key::literal("my-project"), 210));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 220));

    ASSERT_TRUE(materialized.has_value());
    EXPECT_EQ(materialized->session.as_str(), "my-project");
    EXPECT_EQ(materialized->template_name.as_str(), "dev");
    EXPECT_EQ(materialized->path, std::filesystem::temp_directory_path());
}

TEST(AppAssemblyTest, CommandPromptCompletesRemembersAndGuardsDestructiveActions) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all());
    EXPECT_TRUE(app.handle_key(ui::Key::character(':'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::literal("kill-p"), 110));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kTab), 120));
    EXPECT_NE(render_to_string(app).find("kill-pane"), std::string::npos);
    EXPECT_TRUE(app.handle_key(ui::Key::literal(" %1"), 130));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 140));
    EXPECT_NE(render_to_string(app).find("Kill pane"), std::string::npos);
    EXPECT_TRUE(fake.status_calls.empty());
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEscape), 150));
    EXPECT_TRUE(app.handle_key(ui::Key::character(':'), 160));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowUp), 170));
    EXPECT_NE(render_to_string(app).find("kill-pane %1"), std::string::npos);
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEscape), 180));
    EXPECT_TRUE(fake.status_calls.empty());
}

TEST(AppAssemblyTest, QuitCancelsBackgroundSaveAndWaitsForCompletion) {
    FakeRunner fake;
    std::atomic<bool> stopped{false};
    AppDependencies dependencies;
    dependencies.tmux_runner = fake.command_runner();
    dependencies.snapshot_lister = []() -> Result<std::vector<snapshots::Snapshot>> {
        return std::vector<snapshots::Snapshot>{};
    };
    dependencies.snapshot_saver = [&](std::stop_token stop) -> Result<void> {
        while (!stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        stopped = true;
        return std::unexpected(Error{ErrorKind::kCancelled, "save cancelled"});
    };
    App app{std::move(dependencies)};
    ASSERT_TRUE(app.handle_action(actions::SaveSnapshot{}, 100));
    ASSERT_TRUE(app.handle_action(actions::Quit{}, 110));
    EXPECT_FALSE(app.quit_requested());
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (!app.quit_requested() && std::chrono::steady_clock::now() < deadline) {
        app.tick(120);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    EXPECT_TRUE(stopped.load());
    EXPECT_TRUE(app.quit_requested());
}

TEST(AppAssemblyTest, QuitKeyRequestsQuit) {
    FakeRunner fake;
    auto app = make_app(fake);

    EXPECT_TRUE(app.handle_key(ui::Key::character('q'), 100));

    EXPECT_TRUE(app.quit_requested());
}

TEST(AppAssemblyTest, GlobalSearchFindsAnotherProjectsPaneAndPreviewsIt) {
    FakeRunner fake;
    fake.multi_session = true;
    auto app = make_app(fake, true);
    ASSERT_TRUE(app.refresh_all());
    ASSERT_TRUE(app.handle_key(ui::Key::character('g'), 100));
    ASSERT_TRUE(app.handle_key(ui::Key::literal("/ops"), 110));
    const auto screen = render_to_string(app);
    EXPECT_NE(screen.find("ops:logs/%9"), std::string::npos);
    EXPECT_NE(screen.find("ops capture"), std::string::npos);
    ASSERT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 120));
    ASSERT_TRUE(app.exit_request());
    EXPECT_EQ(app.exit_request()->argv.back(), "%9");
    EXPECT_EQ(app.state().selected_session()->as_str(), "ops");
}

TEST(AppAssemblyTest, LayoutPickersKeepSourceAndSendStableDestinationIds) {
    FakeRunner fake;
    fake.multi_session = true;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all());
    ASSERT_TRUE(app.handle_key(ui::Key::character('4'), 100));
    ASSERT_TRUE(app.handle_key(ui::Key::character('J'), 110));
    ASSERT_TRUE(app.handle_key(ui::Key::literal("ops"), 120));
    ASSERT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 130));
    ASSERT_FALSE(fake.status_calls.empty());
    EXPECT_EQ(fake.status_calls.back().args,
              (std::vector<std::string>{"join-pane", "-s", "%1", "-t", "@9"}));
    ASSERT_TRUE(app.handle_key(ui::Key::character('L'), 140));
    ASSERT_TRUE(app.handle_key(ui::Key::literal("tiled"), 150));
    ASSERT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 160));
    EXPECT_EQ(fake.status_calls.back().args,
              (std::vector<std::string>{"select-layout", "-t", "@1", "tiled"}));
}

TEST(AppAssemblyTest, CompactLayoutSupportsEveryPanelAndPromptsAtSixtyByEighteen) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all());
    for (const auto key : {'0', '1', '2', '3', '4', '5'}) {
        ASSERT_TRUE(app.handle_key(ui::Key::character(key), 100));
        const auto screen = render_to_string(app, 60, 18);
        EXPECT_EQ(screen.find("Terminal too small"), std::string::npos);
        EXPECT_NE(screen.find("Sessions"), std::string::npos);
    }
    ASSERT_TRUE(app.handle_key(ui::Key::character(':'), 110));
    ASSERT_TRUE(app.handle_key(ui::Key::literal(std::string(100, 'a') + "END"), 120));
    EXPECT_NE(render_to_string(app, 60, 18).find("END"), std::string::npos);
    EXPECT_NE(render_to_string(app, 59, 18).find("Terminal too small"), std::string::npos);
}

TEST(AppAssemblyTest, SlowBackgroundQueriesDoNotBlockInputOrQuit) {
    std::atomic<bool> querying{false};
    AppDependencies dependencies;
    dependencies.live_updates = true;
    dependencies.snapshot_lister = []() -> Result<std::vector<snapshots::Snapshot>> {
        return std::vector<snapshots::Snapshot>{};
    };
    dependencies.tmux_runner.run = [&](std::span<const std::string>,
                                       const tmux::RunConfig& config) -> Result<std::string> {
        querying = true;
        while (!config.command_options.stop_token.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        return std::unexpected(Error{ErrorKind::kCancelled, "cancelled"});
    };
    App app{std::move(dependencies)};
    const auto started = std::chrono::steady_clock::now();
    ASSERT_TRUE(app.refresh_all());
    ASSERT_TRUE(app.handle_key(ui::Key::character('4'), 100));
    ASSERT_TRUE(app.handle_key(ui::Key::character('q'), 110));
    EXPECT_TRUE(app.quit_requested());
    EXPECT_LT(std::chrono::steady_clock::now() - started, std::chrono::milliseconds{100});
}

TEST(AppAssemblyTest, AttachActionSetsExitRequestAndQuit) {
    FakeRunner fake;
    auto app = make_app(fake);

    const auto handled = app.handle_action(
        actions::AttachSession{.session = tmux::SessionName::from_validated("dev")}, 100);

    ASSERT_TRUE(handled.has_value()) << handled.error().display();
    ASSERT_TRUE(app.exit_request().has_value());
    EXPECT_EQ(app.exit_request()->argv,
              (std::vector<std::string>{"tmux", "attach-session", "-t", "dev"}));
    EXPECT_TRUE(app.quit_requested());
}

TEST(AppAssemblyTest, PanelKeybindAttachesSelectedSession) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 110));

    ASSERT_TRUE(app.exit_request().has_value());
    EXPECT_EQ(app.exit_request()->argv,
              (std::vector<std::string>{"tmux", "attach-session", "-t", "dev"}));
}

TEST(AppAssemblyTest, PanelKeybindSwitchesSelectedSessionWhenInsideTmux) {
    FakeRunner fake;
    auto app = App{AppDependencies{
        .tmux_runner = fake.command_runner(),
        .run_config = {},
        .snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> {
            return std::vector<snapshots::Snapshot>{};
        },
        .template_materializer = {},
        .snapshot_restorer = {},
        .snapshot_deleter = {},
        .session_visit_recorder = {},
        .inside_tmux = true,
        .current_pane = {},
    }};
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 110));

    ASSERT_TRUE(app.exit_request().has_value());
    EXPECT_EQ(app.exit_request()->argv,
              (std::vector<std::string>{"tmux", "switch-client", "-t", "dev"}));
}

TEST(AppAssemblyTest, PanelKeybindSwitchesSelectedWindowAndPane) {
    FakeRunner fake;
    auto app = make_app(fake, true);
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('3'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 110));
    ASSERT_TRUE(app.exit_request().has_value());
    EXPECT_EQ(app.exit_request()->argv,
              (std::vector<std::string>{"tmux", "switch-client", "-t", "@1"}));

    FakeRunner pane_fake;
    auto pane_app = make_app(pane_fake, true);
    ASSERT_TRUE(pane_app.refresh_all().has_value());
    EXPECT_TRUE(pane_app.handle_key(ui::Key::character('4'), 120));
    EXPECT_TRUE(pane_app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 130));
    ASSERT_TRUE(pane_app.exit_request().has_value());
    EXPECT_EQ(pane_app.exit_request()->argv,
              (std::vector<std::string>{"tmux", "switch-client", "-t", "%1"}));
}

TEST(AppAssemblyTest, ExitActionsRecordSessionVisit) {
    FakeRunner fake;
    std::vector<std::string> visits;
    auto app = App{AppDependencies{
        .tmux_runner = fake.command_runner(),
        .run_config = {},
        .snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> {
            return std::vector<snapshots::Snapshot>{};
        },
        .template_materializer = {},
        .snapshot_restorer = {},
        .snapshot_deleter = {},
        .session_visit_recorder = [&](const tmux::SessionName& session) -> Result<void> {
            visits.emplace_back(session.as_str());
            return {};
        },
        .inside_tmux = true,
        .current_pane = {},
    }};
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('3'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 110));

    EXPECT_EQ(visits, (std::vector<std::string>{"dev"}));
}

TEST(AppAssemblyTest, PanelKeybindRunsSelectedPaneOperation) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('4'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::character('z'), 110));

    ASSERT_FALSE(fake.status_calls.empty());
    EXPECT_EQ(fake.status_calls.back().args,
              (std::vector<std::string>{"resize-pane", "-Z", "-t", "%1"}));
}

TEST(AppAssemblyTest, PanelKeybindsOpenSnapshotConfirmations) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('5'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::character('l'), 105));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 110));
    EXPECT_NE(render_to_string(app).find("Restore snapshot"), std::string::npos);

    FakeRunner delete_fake;
    auto delete_app = make_app(delete_fake);
    ASSERT_TRUE(delete_app.refresh_all().has_value());
    EXPECT_TRUE(delete_app.handle_key(ui::Key::character('5'), 120));
    EXPECT_TRUE(delete_app.handle_key(ui::Key::character('l'), 125));
    EXPECT_TRUE(delete_app.handle_key(ui::Key::character('x'), 130));
    EXPECT_NE(render_to_string(delete_app).find("Delete snapshot"), std::string::npos);
}

TEST(AppAssemblyTest, SnapshotRestoreCompletionIsPublishedOnTick) {
    FakeRunner fake;
    std::vector<std::filesystem::path> restored;
    auto app = App{AppDependencies{
        .tmux_runner = fake.command_runner(),
        .run_config = {},
        .snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> {
            return std::vector<snapshots::Snapshot>{
                snapshot("/tmp/tmux_resurrect_20260503T150000.txt"),
            };
        },
        .template_materializer = {},
        .snapshot_restorer = [&](const actions::RestoreSnapshot& action) -> Result<void> {
            restored.push_back(action.path);
            return {};
        },
        .snapshot_deleter = {},
        .session_visit_recorder = {},
        .current_pane = {},
    }};
    ASSERT_TRUE(app.refresh_all().has_value());

    EXPECT_TRUE(app.handle_key(ui::Key::character('5'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::character('l'), 110));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 120));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowRight), 130));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 140));
    app.tick(140);

    ASSERT_EQ(restored.size(), 1U);
    EXPECT_EQ(restored[0], std::filesystem::path{"/tmp/tmux_resurrect_20260503T150000.txt"});
    EXPECT_EQ(app.state().snapshot_restore().status, SnapshotRestoreStatus::kSucceeded);
    EXPECT_NE(render_to_string(app).find("restore: Restore complete"), std::string::npos);
}

TEST(AppAssemblyTest, SwitchingOutsideSelectedServerKeepsTuiOpen) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());
    const auto switched = app.handle_action(
        actions::SwitchSession{.target = tmux::SessionName::from_validated("dev")}, 100);
    EXPECT_FALSE(switched.has_value());
    EXPECT_FALSE(app.quit_requested());
    EXPECT_FALSE(app.exit_request().has_value());
    EXPECT_NE(render_to_string(app).find("Switch needs a client"), std::string::npos);
}

TEST(AppAssemblyTest, ConfirmationOverlayAcceptsPendingKillSession) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());

    ASSERT_TRUE(app.handle_action(
                       actions::KillSession{
                           .session = tmux::SessionName::from_validated("dev"),
                       },
                       100)
                    .has_value());
    EXPECT_NE(render_to_string(app).find("Kill session"), std::string::npos);

    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowRight), 110));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 120));

    ASSERT_FALSE(fake.status_calls.empty());
    EXPECT_EQ(fake.status_calls.back().args,
              (std::vector<std::string>{"kill-session", "-t", "dev"}));
}

void submit_text(App& app, std::string_view text) {
    EXPECT_TRUE(app.handle_key(ui::Key::character('u', true), 100));
    for (const char ch : text) {
        EXPECT_TRUE(app.handle_key(ui::Key::character(ch), 110));
    }
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 120));
}

TEST(AppAssemblyTest, CreatesSessionAndWindowWithChosenDirectory) {
    for (const char panel : {'2', '3'}) {
        FakeRunner fake;
        auto app = make_app(fake);
        ASSERT_TRUE(app.refresh_all().has_value());
        EXPECT_TRUE(app.handle_key(ui::Key::character(panel), 100));
        EXPECT_TRUE(app.handle_key(ui::Key::character('n'), 110));
        submit_text(app, "scratch");
        EXPECT_TRUE(fake.status_calls.empty());
        EXPECT_NE(render_to_string(app).find("Working directory"), std::string::npos)
            << "panel: " << panel << '\n'
            << render_to_string(app);
        submit_text(app, "/tmp");
        ASSERT_EQ(fake.status_calls.size(), 1U);
        const auto expected =
            panel == '2'
                ? std::vector<std::string>{"new-session", "-d", "-s", "scratch", "-c", "/tmp"}
                : std::vector<std::string>{
                      "new-window", "-t", "dev", "-n", "scratch", "-c", "/tmp"};
        EXPECT_EQ(fake.status_calls.front().args, expected);
    }
}

TEST(AppAssemblyTest, RenamesSelectedSessionAndWindow) {
    for (const char panel : {'2', '3'}) {
        FakeRunner fake;
        auto app = make_app(fake);
        ASSERT_TRUE(app.refresh_all().has_value());
        EXPECT_TRUE(app.handle_key(ui::Key::character(panel), 100));
        EXPECT_TRUE(app.handle_key(ui::Key::character('R'), 110));
        submit_text(app, "renamed");
        ASSERT_EQ(fake.status_calls.size(), 1U);
        const auto expected =
            panel == '2' ? std::vector<std::string>{"rename-session", "-t", "dev", "renamed"}
                         : std::vector<std::string>{"rename-window", "-t", "@1", "renamed"};
        EXPECT_EQ(fake.status_calls.front().args, expected);
    }
}

TEST(AppAssemblyTest, InvalidNameOrDirectoryDoesNotCreateSession) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());
    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::character('n'), 110));
    submit_text(app, "bad:name");
    EXPECT_TRUE(fake.status_calls.empty());
    EXPECT_TRUE(app.handle_key(ui::Key::character('n'), 130));
    submit_text(app, "good-name");
    submit_text(app, "/lazytmux-nonexistent-directory");
    EXPECT_TRUE(fake.status_calls.empty());
    EXPECT_NE(render_to_string(app).find("Working directory does not exist"), std::string::npos);
}

TEST(AppAssemblyTest, CancelingManagementInputDoesNotRunCommands) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());
    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::character('n'), 110));
    submit_text(app, "scratch");
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEscape), 130));
    EXPECT_TRUE(fake.status_calls.empty());
    EXPECT_EQ(render_to_string(app).find("Working directory"), std::string::npos);
}

TEST(AppAssemblyTest, FilteringConsumesActionAndQuitKeys) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());
    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::character('/'), 110));
    for (const char ch : std::string{"qxrT123"}) {
        EXPECT_TRUE(app.handle_key(ui::Key::character(ch), 120));
    }
    EXPECT_FALSE(app.quit_requested());
    EXPECT_TRUE(fake.status_calls.empty());
    EXPECT_EQ(app.shell().focus().current()->as_str(), "sessions");
    EXPECT_TRUE(app.state().filter(PanelKind::kSessions).is_active());
}

TEST(AppAssemblyTest, LiteralPasteCannotTriggerGlobalOrConfirmationActions) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all());
    (void)app.handle_key(ui::Key::literal("q"), 100);
    EXPECT_FALSE(app.quit_requested());
    EXPECT_TRUE(fake.status_calls.empty());
    ASSERT_TRUE(app.handle_action(
        actions::KillSession{.session = tmux::SessionName::from_validated("dev")}, 110));
    (void)app.handle_key(ui::Key::literal("y\n"), 120);
    EXPECT_TRUE(fake.status_calls.empty());
    EXPECT_NE(render_to_string(app).find("Kill session"), std::string::npos);
}

TEST(AppAssemblyTest, RestoreRequiresClientOnSelectedServerBeforeWorkerStarts) {
    std::vector<std::vector<std::string>> calls;
    AppDependencies dependencies;
    dependencies.run_config.socket = tmux::SocketSelection::named("selected");
    dependencies.tmux_runner.run = [&](std::span<const std::string> args,
                                       const tmux::RunConfig& config) -> Result<std::string> {
        EXPECT_EQ(config.socket.value, "selected");
        calls.emplace_back(args.begin(), args.end());
        return "";
    };
    App app{std::move(dependencies)};
    ASSERT_TRUE(app.handle_action(actions::RestoreSnapshot{.path = "/tmp/missing-snapshot"}, 100));
    (void)app.handle_key(ui::Key::named(ui::KeyCode::kArrowRight), 110);
    (void)app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 120);
    ASSERT_EQ(calls.size(), 1U);
    EXPECT_EQ(calls.front().front(), "list-clients");
    EXPECT_EQ(app.state().snapshot_restore().status, SnapshotRestoreStatus::kFailed);
    EXPECT_NE(app.state().snapshot_restore().message.find("Attach a client"), std::string::npos);
    (void)app.handle_key(ui::Key::character('q'), 130);
    EXPECT_TRUE(app.quit_requested());
}

TEST(AppAssemblyTest, StartupFrecencyControlsSessionOrderAndInitialSelection) {
    FakeRunner fake;
    fake.multi_session = true;
    AppDependencies dependencies;
    dependencies.tmux_runner = fake.command_runner();
    dependencies.snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> { return {}; };
    dependencies.frecency_index.emplace();
    dependencies.frecency_index->visit(tmux::SessionName::from_validated("ops"), 1000);
    dependencies.frecency_now = 1000;
    dependencies.startup_warnings = {"A recoverable configuration warning"};
    App app{std::move(dependencies)};
    ASSERT_TRUE(app.refresh_all().has_value());
    ASSERT_EQ(app.state().sessions().size(), 2U);
    EXPECT_EQ(app.state().sessions().front().name.as_str(), "ops");
    EXPECT_EQ(app.state().selected_session()->as_str(), "ops");
    app.tick(500000);
    EXPECT_NE(render_to_string(app).find("A recoverable configuration warning"), std::string::npos);
    app.tick(500001);
    EXPECT_EQ(app.shell().notifications().active().size(), 1U);
}

TEST(AppAssemblyTest, KillSelectedPaneConfirmsAndKillsAnOrdinaryPane) {
    FakeRunner fake;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());
    EXPECT_TRUE(app.handle_key(ui::Key::character('4'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::character('x'), 110));
    EXPECT_NE(render_to_string(app).find("Kill pane"), std::string::npos);
    EXPECT_TRUE(fake.status_calls.empty());
    EXPECT_TRUE(app.handle_key(ui::Key::character('q'), 120));
    EXPECT_FALSE(app.quit_requested());
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowRight), 130));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 140));
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls.front().args, (std::vector<std::string>{"kill-pane", "-t", "%1"}));
}

TEST(AppAssemblyTest, FilterSelectsVisibleTargetAndClearsHiddenTargets) {
    FakeRunner fake;
    fake.multi_session = true;
    auto app = make_app(fake);
    ASSERT_TRUE(app.refresh_all().has_value());
    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::character('/'), 110));
    submit_text(app, "ops");
    ASSERT_TRUE(app.state().selected_session().has_value());
    EXPECT_EQ(app.state().selected_session()->as_str(), "ops");
    ASSERT_TRUE(app.state().selected_pane().has_value());
    EXPECT_EQ(app.state().selected_pane()->as_str(), "%9");
    EXPECT_TRUE(app.handle_key(ui::Key::character('/'), 130));
    submit_text(app, "no-match");
    EXPECT_TRUE(app.handle_key(ui::Key::character('r'), 135));
    EXPECT_FALSE(app.state().selected_session().has_value());
    EXPECT_FALSE(app.state().selected_pane().has_value());
    EXPECT_TRUE(app.handle_key(ui::Key::character('x'), 140));
    EXPECT_TRUE(fake.status_calls.empty());
    EXPECT_EQ(render_to_string(app).find("Kill session"), std::string::npos);
}

TEST(AppAssemblyTest, NestedSwitchWaitsForConfirmationBeforeRecordingVisit) {
    FakeRunner fake;
    std::vector<std::string> visits;
    App app{AppDependencies{
        .tmux_runner = fake.command_runner(),
        .run_config = {},
        .snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> { return {}; },
        .template_materializer = {},
        .snapshot_restorer = {},
        .snapshot_deleter = {},
        .session_visit_recorder = [&](const tmux::SessionName& name) -> Result<void> {
            visits.emplace_back(name.as_str());
            return {};
        },
        .inside_tmux = true,
        .current_pane = {},
        .tmux_ancestor_count = 2,
    }};
    ASSERT_TRUE(app.refresh_all().has_value());
    EXPECT_TRUE(app.handle_key(ui::Key::character('2'), 100));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 110));
    EXPECT_FALSE(app.quit_requested());
    EXPECT_TRUE(visits.empty());
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEscape), 120));
    EXPECT_FALSE(app.quit_requested());
    EXPECT_TRUE(visits.empty());
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 130));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kArrowRight), 140));
    EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEnter), 150));
    EXPECT_TRUE(app.quit_requested());
    EXPECT_EQ(visits, (std::vector<std::string>{"dev"}));
    ASSERT_TRUE(app.exit_request().has_value());
    EXPECT_EQ(app.exit_request()->argv,
              (std::vector<std::string>{"tmux", "switch-client", "-t", "dev"}));
}

}  // namespace
}  // namespace lazytmux
