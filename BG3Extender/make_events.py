import os, re

event_re = r'^EVENT(?P<type>[A-Z_]*)\((?P<args>[^)]+)\)$'

class EventsPreprocessor:
    def __init__(self):
        self.lines = ''
        self.next_event_id = 0

    def load_file(self, path):
        with open(path, 'r') as header:
            for line in header.readlines():
                line = line.strip()
                self.lines += self.preprocess_line(line) + "\n"

    def preprocess_line(self, line):
        match = re.match(event_re, line)
        if match is not None:
            event_id = self.next_event_id
            self.next_event_id += 1
            return 'DECLARE_EVENT' + match.group('type') + '(' + str(event_id) + ', ' + match.group('args')+ ')'
        
        if line:
            print("Unrecognized event definition: " + line)
        return ""


def get_most_recent_change():
    return os.path.getmtime('GameDefinitions/Events.inl')


os.makedirs('GameDefinitions/Generated', exist_ok=True)
outputs = (
    'GameDefinitions/Generated/Events.inl',
    'GameDefinitions/Generated/EventsMeta.h',
)
# An interrupted run may have updated only a subset of the generated files.
latest_input = max(get_most_recent_change(), os.path.getmtime(__file__))
if all(os.path.isfile(path) and os.path.getmtime(path) > latest_input for path in outputs):
    print("No event definition changes detected (based on file modification time); skipping generation step")
    exit(0)


preprocessor = EventsPreprocessor()
preprocessor.load_file('GameDefinitions/Events.inl')

events_meta = '#pragma once\n'
events_meta += 'BEGIN_SE()\n'
events_meta += 'static constexpr int EventRegistrySize = ' + str(preprocessor.next_event_id) + ';\n'
events_meta += 'END_SE()\n'

for path, contents in zip(outputs, (preprocessor.lines, events_meta)):
    with open(path, 'w') as f:
        f.write(contents)
