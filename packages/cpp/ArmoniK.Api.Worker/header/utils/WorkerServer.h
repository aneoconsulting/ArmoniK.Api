/**
 * @file WorkerServer.h
 * @brief Contains the WorkerServer class, which represents the worker server for ArmoniK API.
 */
#pragma once
#include <functional>
#include <grpcpp/create_channel.h>
#include <grpcpp/security/credentials.h>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

#include "grpcpp/server_builder.h"

#include "agent_common.pb.h"
#include "agent_service.grpc.pb.h"

#include "Worker/ProcessStatus.h"
#include "Worker/TaskHandler.h"
#include "exceptions/ArmoniKApiException.h"
#include "logger/formatter.h"
#include "logger/logger.h"
#include "logger/writer.h"
#include "options/ComputePlane.h"
#include "options/GrpcSocketType.h"
#include "utils/Configuration.h"

using namespace armonik::api::grpc::v1::agent;

namespace armonik {
namespace api {
namespace worker {
/**
 * @class WorkerServer
 * @brief Represents the worker server for ArmoniK API.
 */
class WorkerServer {
public:
  common::logger::Logger logger;

private:
  std::unique_ptr<::grpc::Service> service_; ///< Registered worker service, declared first to outlive the server
  ::grpc::ServerBuilder builder_;
  ::grpc::ChannelArguments channel_arguments_;
  std::unique_ptr<::grpc::Server> instance_server; ///< Unique pointer to the gRPC server instance
  std::shared_ptr<::grpc::Channel> channel;        ///< Shared pointer to the gRPC channel
  std::mutex mutex_;                               ///< Guards instance_server and shutdown_requested_
  bool shutdown_requested_ = false;                ///< Set by shutdown(), so that a later run() returns at once

public:
  /**
   * @brief Constructor for the WorkerServer class.
   * @param configuration A shared pointer to the Configuration object.
   */
  explicit WorkerServer(const common::utils::Configuration &configuration)
      : logger(common::logger::writer_console(), common::logger::formatter_clef()) {
    logger.local_context_generator_add("threadId", []() {
      std::stringstream ss;
      ss << std::this_thread::get_id();
      return ss.str();
    });
    logger.global_context_add("container", "ArmoniK.Worker");
    logger.info("Creating worker");

    try {
      common::options::ComputePlane compute_plane(configuration);

      logger.info("Worker address : " + compute_plane.get_server_address());
      logger.info("Agent address : " + compute_plane.get_agent_address());

      // Error handling for server address
      if (compute_plane.get_server_address().empty()) {
        throw std::runtime_error("Server address is empty.");
      }

      builder_.AddListeningPort(compute_plane.get_server_address(), ::grpc::InsecureServerCredentials());
      builder_.SetMaxReceiveMessageSize(-1);

      logger.info("Initialize and register worker");

      // Create a gRPC channel to communicate with the server
      const std::string agent_address = compute_plane.get_agent_address();
      if (agent_address.empty()) {
        throw std::runtime_error("Agent address is empty.");
      }
      auto socket_type = compute_plane.get_agent_socket_type();
      if (socket_type == common::options::grpc_socket_type::UnixDomainSocket) {
        channel_arguments_.SetString(GRPC_ARG_DEFAULT_AUTHORITY, "localhost");
        channel = CreateCustomChannel(agent_address, ::grpc::InsecureChannelCredentials(), channel_arguments_);
      } else {
        channel = CreateChannel(agent_address, ::grpc::InsecureChannelCredentials());
      }
    } catch (const std::exception &e) {
      std::stringstream ss;
      ss << "Error initializing WorkerServer: " << e.what();
      throw armonik::api::common::exceptions::ArmoniKApiException(ss.str());
    }
  }

  /**
   * @brief Create a WorkerServer instance with the given configuration.
   * @tparam Worker The worker class to be used
   * @tparam Args Argument types to construct the worker, apart from the agent stub
   * @param configuration Shared pointer to the Configuration object
   * @param args Arguments to construct the worker, apart from the agent stub
   * @return A shared pointer to the created WorkerServer instance
   */
  template <class Worker, typename... Args>
  static std::shared_ptr<WorkerServer> create(common::utils::Configuration configuration, Args &&...args) {
    auto worker_server = std::make_shared<WorkerServer>(std::move(configuration));
    worker_server->service_.reset(new Worker(Agent::NewStub(worker_server->channel), static_cast<Args &&>(args)...));
    worker_server->builder_.RegisterService(worker_server->service_.get());
    worker_server->logger.info("Finish to register new worker");

    return worker_server;
  }

  /**
   * @brief Starts the server and blocks until shutdown() is called.
   *
   * The worker is destroyed with the WorkerServer. The server does not handle signals: to stop on SIGTERM, the
   * application calls shutdown() from its own signal handling, for example a thread blocked in sigwait.
   */
  void run() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (shutdown_requested_) {
        return;
      }
      instance_server = builder_.BuildAndStart();
      if (!instance_server) {
        throw armonik::api::common::exceptions::ArmoniKApiException("Failed to start the worker server");
      }
    }
    instance_server->Wait();
  }

  /**
   * @brief Stops the server: waits for in-flight tasks to complete, then makes run() return.
   *
   * Thread-safe. Must not be called from a task, as it waits for that task to complete.
   */
  void shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    shutdown_requested_ = true;
    if (instance_server) {
      instance_server->Shutdown();
    }
  }
};
} // namespace worker
} // namespace api
} // namespace armonik
