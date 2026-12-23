// Compiled when the build is configured, to know whether DXC has the pointers our programs use, in the ways they use them: a
// table behind a pointer that is itself read from behind another, and a record read whole from the table.

struct Record {
    float3 position;
    float scale;
    uint words[4];
};

template<typename T, uint count>
struct TableOf {
    T at[count];
};

struct Root {
    vk::BufferPointer<TableOf<Record, 1024>, 16> records;
    vk::BufferPointer<TableOf<uint, 1024>, 4> numbers;
};

struct PushConstants {
    vk::BufferPointer<Root, 8> root;
};

[[vk::push_constant]] PushConstants g_push;

Record GetRecord(uint number) {
    const Root root = g_push.root.Get();
    return root.records.Get().at[number];
}

float4 Check(uint id : SV_InstanceID) : SV_Position {
    const Root root = g_push.root.Get();
    const Record record = GetRecord(root.numbers.Get().at[id]);
    return float4(record.position * record.scale, record.words[id & 3]);
}
