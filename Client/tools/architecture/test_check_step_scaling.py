"""Tests for check_step_scaling.py on small made-up sources.

    python3 -I -m unittest discover -s Client/tools/architecture -p 'test_check_step_scaling.py' -v
"""
import contextlib
import io
import pathlib
import tempfile
import unittest

import check_step_scaling

HEADER = 'address\tfile\tfunction\twhat\tclass\ttest\n'

STEP_TABLE = ('constexpr std::array<FrameStage<GameFrame>, 2> StepStages{{\n'
              '    {"camera shake", 0x636dc2, &CalmTheCameraShake},\n'
              '    {"objects", 0x63706a, &Stage<&StepTheObjects>},\n'
              '}};\n')

CALM = ('StageResult CalmTheCameraShake(GameFrame& frame)\n'
        '{\n'
        '    const float decay = frame.context.world->Time().Decay(ShakeDecay); // 0x636dce\n'
        '    return FrameFlow::Next;\n'
        '}\n')

DRAW = ('void DrawTheBird(const Pass& pass)\n'
        '{\n'
        '    if (pass.originalFrame)\n'
        '        Flap();\n'
        '}\n')


def row(address, file, function, kind, what='an amount', test='-'):
    return f'{address}\t{file}\t{function}\t{what}\t{kind}\t{test}\n'


class StagesTest(unittest.TestCase):
    def test_a_step_table_gives_each_stage_its_function_and_address(self):
        found = check_step_scaling.stages(STEP_TABLE, 'game/Scenes/GameStepStages.cpp')
        self.assertEqual([(stage.name, stage.address, stage.function) for stage in found],
                         [('camera shake', 0x636dc2, 'CalmTheCameraShake'), ('objects', 0x63706a, 'StepTheObjects')])

    def test_a_stage_wrapped_twice_gives_the_innermost_function(self):
        text = ('constexpr std::array<FrameStage<GameFrame>, 1> WorldStepStages{{\n'
                '    {"joints", 0x637123, &OnTheReferenceSteps<&Stage<&StepTheJoints>>},\n'
                '}};\n')
        found = check_step_scaling.stages(text, 'game/Scenes/GameStepStages.cpp')
        self.assertEqual([(stage.name, stage.function) for stage in found], [('joints', 'StepTheJoints')])

    def test_a_draw_table_has_no_step_stages(self):
        self.assertEqual(check_step_scaling.stages(STEP_TABLE, 'game/Scenes/GameDrawStages.cpp'), [])

    def test_a_table_of_step_frames_is_a_step_table_in_any_file(self):
        text = ('    static constexpr std::array<FrameStage<StepFrame>, 1> Stages{{\n'
                '        {"music", 0, &PlayTheMusic},\n'
                '        {"scene", 0x63778c, &OnTheScene<&LoginScene::StepTheScene>},\n'
                '    }};\n')
        found = check_step_scaling.stages(text, 'game/Scenes/LoginScene.cpp')
        self.assertEqual([(stage.name, stage.address, stage.function) for stage in found],
                         [('music', 0, 'PlayTheMusic'), ('scene', 0x63778c, 'LoginScene::StepTheScene')])


class BranchesTest(unittest.TestCase):
    def test_a_condition_on_the_original_frame_is_a_branch_of_its_function(self):
        found = check_step_scaling.branches(DRAW, 'game/Fauna/FaunaDrawing.cpp')
        self.assertEqual([(branch.function, branch.line) for branch in found], [('DrawTheBird', 3)])

    def test_ternaries_and_negations_are_branches(self):
        text = ('void F(const Pass& pass)\n{\n    auto& random = pass.originalFrame ? a : b;\n'
                '    if (!pass.originalFrame)\n        return;\n}\n')
        self.assertEqual([branch.line for branch in check_step_scaling.branches(text, 'A.cpp')], [3, 4])

    def test_a_comparison_of_the_drawn_frame_count_is_a_branch(self):
        text = ('Camera F(int frames)\n{\n    if (frames == 0)\n        return Last();\n'
                '    m_projecting = pass.originalFrames > 0;\n    return Next();\n}\n')
        self.assertEqual([branch.line for branch in check_step_scaling.branches(text, 'A.cpp')], [3, 5])

    def test_setting_or_passing_the_flag_and_comments_are_not_branches(self):
        text = ('void F(bool originalFrame)\n{\n    pass.originalFrame = originalFrame;\n'
                '    Draw({.originalFrame = originalFrame, .originalFrames = 1});\n'
                '    // if (originalFrame) in a comment\n}\n')
        self.assertEqual(check_step_scaling.branches(text, 'A.cpp'), [])


class CallsTest(unittest.TestCase):
    def test_a_call_gives_the_address_its_line_cites(self):
        found = check_step_scaling.calls(CALM, 'game/Scenes/GameStepStages.cpp')
        self.assertEqual([(call.line, call.address) for call in found], [(3, '0x636dce')])

    def test_a_call_through_a_pointer_or_a_time_parameter_counts(self):
        text = ('void F(const Kernel::StepTime& time, const Pass& pass)\n{\n'
                '    const float keys = time.FrameRate(speed); // 0x5099a2\n'
                '    if (!pass.time->ReferenceStep())\n        return;\n}\n')
        self.assertEqual([(call.line, call.address) for call in check_step_scaling.calls(text, 'A.cpp')],
                         [(3, '0x5099a2'), (4, None)])

    def test_a_call_on_a_function_that_returns_the_time_counts(self):
        text = ('void F(const Context& context)\n{\n'
                '    actor.dyingTime = Sum(actor.dyingTime, TimeOf(context).Rate(step)); // 0x4fba5f\n'
                '    if (context.world.Time().ReferenceStep()) // 0x4fd77b\n        return;\n}\n')
        self.assertEqual([(call.line, call.address) for call in check_step_scaling.calls(text, 'A.cpp')],
                         [(3, '0x4fba5f'), (4, '0x4fd77b')])

    def test_an_approach_or_a_whole_value_counts(self):
        text = ('void F(const Kernel::StepTime& time)\n{\n'
                '    const float rate = time.Approach(AlphaRate); // 0x4e9a12\n'
                '    angle = Turn(time.Whole(angle), target); // 0x4e9b5f\n'
                '    share = time.FrameApproach(Third); // 0x636241\n}\n')
        self.assertEqual([(call.line, call.address) for call in check_step_scaling.calls(text, 'A.cpp')],
                         [(3, '0x4e9a12'), (4, '0x4e9b5f'), (5, '0x636241')])

    def test_the_length_of_a_step_counts(self):
        text = ('void F(const Kernel::StepTime& time)\n{\n'
                '    clock += time.Length(); // 0x640940\n}\n')
        self.assertEqual([(call.line, call.address) for call in check_step_scaling.calls(text, 'A.cpp')],
                         [(3, '0x640940')])

    def test_a_spread_change_counts(self):
        text = ('void F(const Kernel::StepTime& time)\n{\n'
                '    x = time.Spread(before, x); // 0x51fc80\n}\n')
        self.assertEqual([(call.line, call.address) for call in check_step_scaling.calls(text, 'A.cpp')],
                         [(3, '0x51fc80')])

    def test_a_spread_so_far_counts(self):
        text = ('void F(const Kernel::StepTime* time)\n{\n'
                '    x = time->SpreadSoFar(before, x); // 0x53c670\n}\n')
        self.assertEqual([(call.line, call.address) for call in check_step_scaling.calls(text, 'A.cpp')],
                         [(3, '0x53c670')])

    def test_the_share_since_the_mark_counts(self):
        text = ('void F(const Kernel::StepTime& time)\n{\n'
                '    Place(particle, time.SinceTheMark()); // 0x5471bd\n}\n')
        self.assertEqual([(call.line, call.address) for call in check_step_scaling.calls(text, 'A.cpp')],
                         [(3, '0x5471bd')])

    def test_a_drawn_frame_counts(self):
        text = ('void F(const Kernel::WorldState& world)\n{\n'
                '    if (!world.Time().DrawnFrame()) // 0x50fdc3\n        return;\n}\n')
        self.assertEqual([(call.line, call.address) for call in check_step_scaling.calls(text, 'A.cpp')],
                         [(3, '0x50fdc3')])

    def test_a_comparison_of_the_steps_per_second_asks_the_pace(self):
        text = ('void F(const Kernel::StepTime& time)\n{\n'
                '    if (time.StepsPerSecond() == Kernel::StepRate::Original)\n        return;\n'
                '    const auto rate = time.StepsPerSecond();\n}\n')
        self.assertEqual(check_step_scaling.pace_questions(text), [3])


class CheckStepScalingTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = pathlib.Path(temporary.name)
        self.src = self.root / 'src'
        self.audit = self.root / 'step-scaling.tsv'

    def write(self, file, text):
        path = self.src / file
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')

    def run_check(self, rows):
        self.audit.write_text(HEADER + ''.join(rows), encoding='utf-8')
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            status = check_step_scaling.main(['--src', str(self.src), '--audit', str(self.audit)])
        return status, output.getvalue()

    def complete(self):
        self.write('game/Scenes/GameStepStages.cpp', STEP_TABLE + CALM)
        self.write('game/Fauna/FaunaDrawing.cpp', DRAW)
        return [row('0x636dce', 'game/Scenes/GameStepStages.cpp', 'CalmTheCameraShake', 'decay'),
                row('0x63706a', 'game/Scenes/GameStepStages.cpp', 'StepTheObjects', 'stage'),
                row('-', 'game/Fauna/FaunaDrawing.cpp', 'DrawTheBird', 'none')]

    def test_an_audit_with_every_row_passes(self):
        status, output = self.run_check(self.complete())
        self.assertEqual(status, 0, output)
        self.assertIn('0 missing', output)

    def test_a_stage_without_a_row_fails(self):
        rows = self.complete()
        status, output = self.run_check(rows[0:1] + rows[2:])
        self.assertEqual(status, 1)
        self.assertIn('game/Scenes/GameStepStages.cpp: the stage "objects" (0x63706a, StepTheObjects) has no row',
                      output)

    def test_a_branch_without_a_row_fails(self):
        rows = self.complete()
        status, output = self.run_check(rows[:2])
        self.assertEqual(status, 1)
        self.assertIn('game/Fauna/FaunaDrawing.cpp:3: an original frame branch of DrawTheBird has no row', output)

    def test_a_row_without_its_call_fails(self):
        rows = self.complete() + [row('0x636241', 'game/Scenes/GameStepStages.cpp', 'CalmTheCameraShake', 'rate')]
        status, output = self.run_check(rows)
        self.assertEqual(status, 1)
        self.assertIn('game/Scenes/GameStepStages.cpp: the rate row of 0x636241 has no line calling StepTime that '
                      'cites it', output)

    def test_a_call_without_its_row_fails(self):
        rows = self.complete()
        status, output = self.run_check(rows[1:])
        self.assertEqual(status, 1)
        self.assertIn('game/Scenes/GameStepStages.cpp:7: the call to StepTime cites 0x636dce, which has no row',
                      output)

    def test_a_call_without_an_address_fails(self):
        rows = self.complete()
        self.write('game/Actors/Walk.cpp', 'void Walk(const Kernel::StepTime& time)\n{\n    time.Rate(1.0f);\n}\n')
        status, output = self.run_check(rows)
        self.assertEqual(status, 1)
        self.assertIn('game/Actors/Walk.cpp:3: the call to StepTime cites no address', output)

    def test_a_row_of_a_function_that_is_gone_fails(self):
        rows = self.complete() + [row('-', 'game/Fauna/FaunaDrawing.cpp', 'DrawTheFish', 'none')]
        status, output = self.run_check(rows)
        self.assertEqual(status, 1)
        self.assertIn('game/Fauna/FaunaDrawing.cpp: the row of DrawTheFish names no function there', output)

    def test_an_unknown_class_fails(self):
        rows = self.complete() + [row('0x636dce', 'game/Scenes/GameStepStages.cpp', 'CalmTheCameraShake', 'fast')]
        status, output = self.run_check(rows)
        self.assertEqual(status, 1)
        self.assertIn('class "fast"', output)

    def test_asking_the_pace_outside_the_time_base_and_the_scenes_fails(self):
        rows = self.complete()
        question = 'void F(const Kernel::StepTime& time)\n{\n    if (time.StepsPerSecond() != StepRate::Original)\n    {}\n}\n'
        self.write('game/Fauna/FaunaMotion.cpp', question)
        self.write('game/Scenes/SceneContext.h', question)
        self.write('app/App/GameClient.cpp', question)
        status, output = self.run_check(rows)
        self.assertEqual(status, 1)
        self.assertIn('game/Fauna/FaunaMotion.cpp:3: asks which pace runs; a conversion of Kernel::StepTime answers it',
                      output)
        self.assertNotIn('SceneContext.h:3', output)
        self.assertNotIn('GameClient.cpp:3', output)

    def test_the_time_base_itself_is_not_read(self):
        rows = self.complete()
        self.write('game/Kernel/StepTime.cpp', 'float StepTime::Rate(float a) const\n{\n    return time.Rate(a);\n}\n')
        status, output = self.run_check(rows)
        self.assertEqual(status, 0, output)


if __name__ == '__main__':
    unittest.main()
