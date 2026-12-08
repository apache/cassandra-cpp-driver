/*
  Licensed to the Apache Software Foundation (ASF) under one
  or more contributor license agreements.  See the NOTICE file
  distributed with this work for additional information
  regarding copyright ownership.  The ASF licenses this file
  to you under the Apache License, Version 2.0 (the
  "License"); you may not use this file except in compliance
  with the License.  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.
*/

#include "dse_integration.hpp"
#include "options.hpp"

// TODO: Update test to work with remote deployments
#ifdef _WIN32
#define CHECK_FOR_SKIPPED_TEST SKIP_TEST("Test cannot currently run on Windows");
#elif defined(CASS_USE_LIBSSH2)
#define CHECK_FOR_SKIPPED_TEST                                        \
  do {                                                                \
    if (Options::deployment_type() == CCM::DeploymentType::REMOTE) {  \
      SKIP_TEST("Test cannot currently run using remote deployment"); \
    }                                                                 \
  } while (0);
#else
#define CHECK_FOR_SKIPPED_TEST ((void)0)
#endif

#define CASSANDRA_USER "cassandra"
#define CASSANDRA_PASSWORD "cassandra"

/**
 * Authentication integration tests
 */
class AuthenticationTest : public DseIntegration {
public:

  static void TearDownTestCase() {
    // Cluster configuration modified (remove cluster)
    Options::ccm()->remove_cluster();
  }

  void SetUp() {
    CHECK_FOR_SKIPPED_TEST;
    // TODO: Update test to work with remote deployments
    // Ensure test can run for current configuration
#ifdef _WIN32
    return;
#endif
#ifdef CASS_USE_LIBSSH2
    if (Options::deployment_type() == CCM::DeploymentType::REMOTE) {
      return;
    }
#endif

    // Call the parent setup function (override startup and session connection)
    is_ccm_start_requested_ = false;
    is_session_requested_ = false;
    DseIntegration::SetUp();
  }

protected:

  /**
   * Configure the DSE cluster
   *
   */
  void configure_dse_cluster() {
    // Ensure the cluster is stopped
    ccm_->stop_cluster();

    // Configure the default authentication options
    std::vector<std::string> update_configuration;
    std::vector<std::string> update_dse_configuration;
    if (server_version_ >= "5.0.0") {
      update_configuration.push_back(
          "authenticator:com.datastax.bdp.cassandra.auth.DseAuthenticator");
      update_dse_configuration.push_back("authentication_options.enabled:true");
    }

    if (server_version_ >= "5.0.0") {
      update_dse_configuration.push_back("authentication_options.default_scheme:internal");
      update_dse_configuration.push_back("authentication_options.plain_text_without_ssl:allow");
    }
    ccm_->update_cluster_configuration(update_configuration);
    ccm_->update_cluster_configuration(update_dse_configuration, true);

    // Start the cluster
    ccm_->start_cluster();
    msleep(5000); // DSE may not be 100% available (even though port is available)
  }

  /**
   * Establish a connection to the server and query the system table using
   * DSE internal authentication
   *
   * @param username Username to authenticate
   * @param password Password for username
   * @throws Session::Exception If session could not be established
   */
  void connect_using_internal_authentication_and_query_system_table(const std::string& username,
                                                                    const std::string& password) {
    // Update the CCM configuration for use with internal authentication
    configure_dse_cluster();

    // Build the cluster configuration and establish the session connection
    Cluster cluster = dse::Cluster::build()
                          .with_plaintext_authenticator(username, password)
                          .with_contact_points(contact_points_)
                          .with_schema_metadata(false);
    Session session = cluster.connect();

    // Execute a simple query to ensure authentication
    session.execute(SELECT_ALL_SYSTEM_LOCAL_CQL);
  }
};

/**
 * Perform connection to DSE using internal authentication
 *
 * This test will perform a connection to a DSE server using DSE internal
 * authentication against a single node cluster and execute a simple query.
 *
 * @jira_ticket CPP-350
 * @test_category dse:auth
 * @since 1.0.0
 * @dse_version 5.0.0
 * @expected_result Successful connection and query execution
 */
DSE_INTEGRATION_TEST_F(AuthenticationTest, InternalAuthentication) {
  CHECK_VERSION(5.0.0);
  CHECK_FOR_SKIPPED_TEST;
  CHECK_FAILURE;

  // Connect, and query the system table
  connect_using_internal_authentication_and_query_system_table(CASSANDRA_USER, CASSANDRA_PASSWORD);
}

/**
 * Perform a failing connection to DSE with bad credentials using internal
 * authentication
 *
 * This test will perform a connection to a DSE server using DSE internal
 * authentication against a single node cluster where an attempt is made to
 * authenticate a user with bad credentials.
 *
 * @jira_ticket CPP-350
 * @test_category dse:auth
 * @since 1.0.0
 * @dse_version 5.0.0
 * @expected_result Connection is unsuccessful; Bad credentials
 */
DSE_INTEGRATION_TEST_F(AuthenticationTest, InternalAuthenticationFailure) {
  CHECK_VERSION(5.0.0)
  CHECK_FOR_SKIPPED_TEST;
  CHECK_FAILURE;

  // Attempt to connect and ensure failed connection
  bool is_session_failure = false;
  try {
    connect_using_internal_authentication_and_query_system_table("invalid", "invalid");
  } catch (Session::Exception& se) {
    TEST_LOG(se.what());
    ASSERT_EQ(CASS_ERROR_SERVER_BAD_CREDENTIALS, se.error_code())
        << "Error code is not 'Bad credentials'";
    is_session_failure = true;
  }
  ASSERT_EQ(true, is_session_failure) << "Session connection established";
}
