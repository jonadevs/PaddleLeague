#include "PaddleCollisionMesh.h"

#include "Hash/Blake3.h"

void UPaddleCollisionMesh::GetMeshId(FString& OutMeshId)
{
    FBlake3 Hash;
    for (int32 Index = 0; Index < GetNumSections(); ++Index)
    {
        const FProcMeshSection* Section = GetProcMeshSection(Index);
        if (!Section || !Section->bEnableCollision) continue;

        const int32 Counts[] = {Index, Section->ProcVertexBuffer.Num(), Section->ProcIndexBuffer.Num()};
        Hash.Update(Counts, sizeof(Counts));
        for (const FProcMeshVertex& Vertex : Section->ProcVertexBuffer)
        {
            Hash.Update(&Vertex.Position, sizeof(Vertex.Position));
        }
        Hash.Update(Section->ProcIndexBuffer.GetData(), Section->ProcIndexBuffer.Num() * sizeof(uint32));
    }
    OutMeshId = LexToString(Hash.Finalize());
}
