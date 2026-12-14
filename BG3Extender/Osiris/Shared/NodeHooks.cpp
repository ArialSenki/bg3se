#include "stdafx.h"
#include <Osiris/Shared/NodeHooks.h>
#include <Lua/Osiris/CallbackManager.h>

namespace bg3se
{
    template <typename T>
    class ROWriteAnchor
    {
    public:
        ROWriteAnchor(T * region)
            : region_(region)
        {
            BOOL succeeded = VirtualProtect((LPVOID)region_, sizeof(T), PAGE_READWRITE, &oldProtect_);
            if (!succeeded) Fail("VirtualProtect() on region failed");
        }
        
        ~ROWriteAnchor()
        {
            BOOL succeeded = VirtualProtect((LPVOID)region_, sizeof(T), oldProtect_, &oldProtect_);
            if (!succeeded) Fail("VirtualProtect() on region failed");
        }

    private:
        T * region_;
        DWORD oldProtect_;
    };

    NodeVMTWrappers * gNodeVMTWrappers{ nullptr };

    NodeVMTWrapper::NodeVMTWrapper(NodeVMT * vmt, NodeWrapOptions & options)
        : vmt_(vmt), options_(options)
    {
        originalVmt_ = *vmt_;

        ROWriteAnchor<NodeVMT> _(vmt_);
        if (options_.WrapInsertTuple) {
            vmt_->InsertTuple = &s_WrappedInsertTuple;
        }

        if (options_.WrapDeleteTuple) {
            vmt_->DeleteTuple = &s_WrappedDeleteTuple;
        }

        if (options_.WrapCallQuery) {
            vmt_->CallQuery = &s_WrappedCallQuery;
        }
    }

    NodeVMTWrapper::~NodeVMTWrapper()
    {
        ROWriteAnchor<NodeVMT> _(vmt_);
        *vmt_ = originalVmt_;
    }

    void NodeVMTWrapper::WrappedInsertTuple(Node * node, TuplePtrLL * tuple)
    {
        originalVmt_.InsertTuple(node, tuple);
    }

    void NodeVMTWrapper::WrappedDeleteTuple(Node * node, TuplePtrLL * tuple)
    {
        originalVmt_.DeleteTuple(node, tuple);
    }

    bool NodeVMTWrapper::WrappedCallQuery(Node * node, OsiArgumentDesc * args)
    {
        return originalVmt_.CallQuery(node, args);
    }

    void NodeVMTWrapper::s_WrappedInsertTuple(Node * node, TuplePtrLL * tuple)
    {
        gNodeVMTWrappers->WrappedInsertTuple(node, tuple);
    }

    void NodeVMTWrapper::s_WrappedDeleteTuple(Node * node, TuplePtrLL * tuple)
    {
        gNodeVMTWrappers->WrappedDeleteTuple(node, tuple);
    }

    bool NodeVMTWrapper::s_WrappedCallQuery(Node * node, OsiArgumentDesc * args)
    {
        return gNodeVMTWrappers->WrappedCallQuery(node, args);
    }

    // Osiris calls IsValid/PushDownTuple on every rule it evaluates; leave those alone,
    // only the functions that Lua can subscribe to need a wrapper
    NodeWrapOptions VMTWrapOptions[(unsigned)NodeType::Max + 1] = {
        { false, false, false }, // None
        { true, true, false }, // Database
        { true, true, false }, // Proc
        { false, false, true }, // DivQuery
        { false, false, false }, // And
        { false, false, false }, // NotAnd
        { false, false, false }, // RelOp
        { false, false, false }, // Rule
        { false, false, false }, // InternalQuery
        { false, false, false } // UserQuery
    };

    NodeVMTWrappers::NodeVMTWrappers(NodeVMT ** vmts)
        : vmts_(vmts)
    {
        se_assert(gNodeVMTWrappers == nullptr);
        gNodeVMTWrappers = this;
        for (unsigned i = 1; i < (unsigned)NodeType::Max + 1; i++) {
            wrappers_[i] = std::make_unique<NodeVMTWrapper>(vmts_[i], VMTWrapOptions[i]);
            vmtToTypeMap_[vmts[i]] = (NodeType)i;
        }
    }

    NodeVMTWrappers::~NodeVMTWrappers()
    {
        se_assert(gNodeVMTWrappers == this);
        gNodeVMTWrappers = nullptr;
    }

    NodeType NodeVMTWrappers::GetType(Node * node)
    {
        NodeVMT * vfptr = *reinterpret_cast<NodeVMT **>(node);
        auto typeIt = vmtToTypeMap_.find(vfptr);
        if (typeIt == vmtToTypeMap_.end()) Fail("Called virtual method on a node that could not be identified");
        return typeIt->second;
    }

    NodeVMTWrapper & NodeVMTWrappers::GetWrapper(Node * node)
    {
        NodeType type = GetType(node);
        se_assert(type >= NodeType::Database && type <= NodeType::Max);
        return *wrappers_[(unsigned)type].get();
    }

    void NodeVMTWrappers::WrappedInsertTuple(Node * node, TuplePtrLL * tuple)
    {
        auto & wrapper = GetWrapper(node);

        if (OsirisCallbacksAttachment) {
            OsirisCallbacksAttachment->InsertPreHook(node, tuple, false);
        }

        wrapper.WrappedInsertTuple(node, tuple);

        if (OsirisCallbacksAttachment) {
            OsirisCallbacksAttachment->InsertPostHook(node, tuple, false);
        }
    }

    void NodeVMTWrappers::WrappedDeleteTuple(Node * node, TuplePtrLL * tuple)
    {
        auto & wrapper = GetWrapper(node);

        if (OsirisCallbacksAttachment) {
            OsirisCallbacksAttachment->InsertPreHook(node, tuple, true);
        }

        wrapper.WrappedDeleteTuple(node, tuple);

        if (OsirisCallbacksAttachment) {
            OsirisCallbacksAttachment->InsertPostHook(node, tuple, true);
        }
    }

    bool NodeVMTWrappers::WrappedCallQuery(Node * node, OsiArgumentDesc * args)
    {
        auto & wrapper = GetWrapper(node);

        if (OsirisCallbacksAttachment) {
            OsirisCallbacksAttachment->CallQueryPreHook(node, args);
        }

        bool succeeded = wrapper.WrappedCallQuery(node, args);

        if (OsirisCallbacksAttachment) {
            OsirisCallbacksAttachment->CallQueryPostHook(node, args, succeeded);
        }

        return succeeded;
    }
}
